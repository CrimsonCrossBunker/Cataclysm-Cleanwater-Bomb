-- Domain EOC handlers: dda / eoc_bionics_mutations
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_generic_spell_mutation_act
    local eoc_apply_hair_dye
    local eoc_assign_random_natural_hair_color
    local eoc_avatar_sees_quadraphract_setup
    local eoc_avatar_sees_quadraphract_smoke
    local eoc_bio_change_hair_color
    local eoc_bio_noise_deaf
    local eoc_bio_noise_hearing
    local eoc_bio_noise_quiet_burn_deaf
    local eoc_bio_noise_quiet_burn_hearing
    local eoc_bio_noise_quiet_digestive_deaf
    local eoc_bio_noise_quiet_digestive_hearing
    local eoc_changing_reqs_not_met
    local eoc_quadraphract_deltas
    local eoc_update_quadraphract_walkers
    local eoc_refund_power
    local eoc_generic_spell_mutation
    local eoc_reset_natural_hair_color
    local eoc_quadraphract_setup
    local eoc_quadraphract_smoke
    local eoc_changing_mutate2
    local eoc_start_update_quadraphract_walkers
    local eoc_quadraphract_combat_strategy

    EOC["EOC_BIONIC_WEARMAN_ACTIVATE_MUSIC"] = function(ctx)
    H.eoc_spawn_item(H.u(ctx), "internal_mp3_music_group", 1, true, true, nil)
    return true
    end

    EOC["EOC_BIONIC_WEARMAN_ACTIVATE_RADIO"] = function(ctx)
    H.eoc_spawn_item(H.u(ctx), "internal_mp3_radio_group", 1, true, true, nil)
    return true
    end

    EOC["EOC_BIONIC_WEARMAN_REMOVAL"] = function(ctx)
    do local g = H.safe_id('item', "internal_mp3_music"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
    do local g = H.safe_id('item', "internal_mp3_radio"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
    return true
    end

    COND["EOC_BIO_SONAR_activated"] = function(ctx)
        return (not (H.has_effect(H.u(ctx), "subaquatic_sonar"))) and H.char_has_bionic(H.u(ctx), "bio_sonar")
    end

    EOC["EOC_BIO_SONAR_activated"] = function(ctx)
    if (not (H.has_effect(H.u(ctx), "subaquatic_sonar"))) and H.char_has_bionic(H.u(ctx), "bio_sonar") then
        H.eoc_add_effect(H.u(ctx), "subaquatic_sonar", -1, nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_BIO_SONAR_deactivated"] = function(ctx)
        return H.has_effect(H.u(ctx), "subaquatic_sonar")
    end

    EOC["EOC_BIO_SONAR_deactivated"] = function(ctx)
    if H.has_effect(H.u(ctx), "subaquatic_sonar") then
        do local _eg = H.safe_id('effect', "subaquatic_sonar"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    COND["EOC_DERMATIK_BIRTH"] = function(ctx)
        return ("dermatik" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["EOC_DERMATIK_BIRTH"] = function(ctx)
    if "dermatik" == (H.var_str("context", nil, ctx, "effect", "")) then
        if H.char_vitamin(H.u(ctx), "dermatik_larva_size") >= 1440 then
            if H.has_effect(H.u(ctx), "sleep") then
                do local _eg = H.safe_id('effect', "sleep"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
            end
            H.set_var("global", nil, ctx, "NUM_LARVA", H.char_val_extra(H.u(ctx), "size"))
            services.messages.add(ctx:expand_text(services.translate("<global_val:NUM_LARVA> dermatik larvae bursts out of the bulge of flesh on your <global_val:IMPREGNATED_BODYPART>!")), "bad")
            do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_dermatik_larva") or H.safe_id('monster_group', "mon_dermatik_larva"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = math.floor(H.global_var_num("NUM_LARVA")), min_radius = 1, max_radius = 4 }); 
            end end
            do local _p, _g = (H.creature_snap(H.u(ctx)) or {}).position, H.safe_id('field', "fd_blood"); if _p and _g then services.gameplay.environment.add_field_area(_p, "fd_blood", { radius = 1, intensity = 3 }) end end
            local _u5 = H.u(ctx)
            if _u5 then services.characters.adjust(_u5, { moves = -math.floor((6) * 100) }) end
            H.set_var("global", nil, ctx, "HOW_MUCH_WILL_THIS_SUCK", services.random.native_float(21, 30))
            do local _a, _v = H.u(ctx), "blood"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (H.global_var_num("HOW_MUCH_WILL_THIS_SUCK") * 100); local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
            do local _a, _v = H.u(ctx), "redcells"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (H.global_var_num("HOW_MUCH_WILL_THIS_SUCK") * 100); local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
            H.eoc_add_effect(H.u(ctx), "bleed", (H.global_var_num("HOW_MUCH_WILL_THIS_SUCK") * 60), H.var_str("global", nil, ctx, "IMPREGNATED_BODYPART", ""), nil, nil)
            local _a6 = H.u(ctx)
            if _a6 then services.characters.adjust(_a6, { pain = math.floor((H.global_var_num("HOW_MUCH_WILL_THIS_SUCK") * 2)) }) end
            H.set_char_hp(H.u(ctx), H.var_str("global", nil, ctx, "IMPREGNATED_BODYPART", ""), (H.global_var_num("HOW_MUCH_WILL_THIS_SUCK") * 2), "-=")
        else
            do local _a, _v = H.u(ctx), "mutant_toxin"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = (H.char_vitamin(H.u(ctx), "dermatik_larva_size") / 3); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        end
        do local _eg = H.safe_id('effect', "dermatik_visible"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _a, _v = H.u(ctx), "dermatik_larva_size"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        return true
    end
    return false
    end

    COND["EOC_DERMATIK_BIRTH_INIT"] = function(ctx)
        return ((H.char_vitamin(H.u(ctx), "dermatik_larva_size") >= 1440) and services.random.native_probability((1), (3))) == true
    end

    EOC["EOC_DERMATIK_BIRTH_INIT"] = function(ctx)
    if (H.char_vitamin(H.u(ctx), "dermatik_larva_size") >= 1440) and services.random.native_probability((1), (3)) then
        do local _eg = H.safe_id('effect', "dermatik"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    COND["EOC_DEXTROUS_PAWS_LOSE"] = function(ctx)
        return ("PAWS_LITTLE" == (H.var_str("context", nil, ctx, "trait", ""))) or ("PAWS_RAT" == (H.var_str("context", nil, ctx, "trait", "")))
    end

    EOC["EOC_DEXTROUS_PAWS_LOSE"] = function(ctx)
    if ("PAWS_LITTLE" == (H.var_str("context", nil, ctx, "trait", ""))) or ("PAWS_RAT" == (H.var_str("context", nil, ctx, "trait", ""))) then
        do local _g = H.safe_id('recipe', "prac_dextrous_paws"); if H.u(ctx) and _g then services.recipes.forget(H.u(ctx), _g) end end
        H.set_var("actor", H.u(ctx), ctx, "progress_dextrous_paws_usage", 0)
        services.messages.add(ctx:expand_text(services.translate("You've got your old fingers back.  They feel almost hypermobile compared to before.")), "neutral")
        return true
    end
    return false
    end

    eoc_generic_spell_mutation_act = function(ctx)
    H.eoc_cast_spell(H.u(ctx), H.var_str("context", nil, ctx, "spell_to_cast", ""), false, { targeted = true, message = H.var_str("context", nil, ctx, "message_success", "") })
    return true
    end
    EOC["EOC_GENERIC_SPELL_MUTATION_ACT"] = eoc_generic_spell_mutation_act

    COND["EOC_MARLOSS_B_ADDICTION"] = function(ctx)
        return services.random.native_int(0, H.round_half_away(800)) <= H._jm_addiction_rational(ctx, 800, 20, H.char_addiction(H.u(ctx), "marloss_b", "intensity"))
    end

    EOC["EOC_MARLOSS_B_ADDICTION"] = function(ctx)
    if services.random.native_int(0, H.round_half_away(800)) <= H._jm_addiction_rational(ctx, 800, 20, H.char_addiction(H.u(ctx), "marloss_b", "intensity")) then
        do local _g = H.safe_id('morale', "morale_craving_marloss"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, -5, -30, { duration = services.time.duration(1, 'hour'), decay_start = services.time.duration(30, 'minutes') }) end end
        services.messages.add(ctx:expand_text(services.translate("You daydream about nutty cyan seeds as big as your hand.")), "info")
        if H.char_val_extra(H.u(ctx), "focus") > 40 then
            H.set_char_val_extra(H.u(ctx), "focus", 1, "-=")
        end
        return true
    end
    return false
    end

    COND["EOC_MARLOSS_R_ADDICTION"] = function(ctx)
        return services.random.native_int(0, H.round_half_away(800)) <= H._jm_addiction_rational(ctx, 800, 20, H.char_addiction(H.u(ctx), "marloss_r", "intensity"))
    end

    EOC["EOC_MARLOSS_R_ADDICTION"] = function(ctx)
    if services.random.native_int(0, H.round_half_away(800)) <= H._jm_addiction_rational(ctx, 800, 20, H.char_addiction(H.u(ctx), "marloss_r", "intensity")) then
        do local _g = H.safe_id('morale', "morale_craving_marloss"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, -5, -30, { duration = services.time.duration(1, 'hour'), decay_start = services.time.duration(30, 'minutes') }) end end
        services.messages.add(ctx:expand_text(services.translate("You daydream about luscious pink berries as big as your fist.")), "info")
        if H.char_val_extra(H.u(ctx), "focus") > 40 then
            H.set_char_val_extra(H.u(ctx), "focus", 1, "-=")
        end
        return true
    end
    return false
    end

    COND["EOC_MARLOSS_Y_ADDICTION"] = function(ctx)
        return services.random.native_int(0, H.round_half_away(800)) <= H._jm_addiction_rational(ctx, 800, 20, H.char_addiction(H.u(ctx), "marloss_y", "intensity"))
    end

    EOC["EOC_MARLOSS_Y_ADDICTION"] = function(ctx)
    if services.random.native_int(0, H.round_half_away(800)) <= H._jm_addiction_rational(ctx, 800, 20, H.char_addiction(H.u(ctx), "marloss_y", "intensity")) then
        do local _g = H.safe_id('morale', "morale_craving_marloss"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, -5, -30, { duration = services.time.duration(1, 'hour'), decay_start = services.time.duration(30, 'minutes') }) end end
        services.messages.add(ctx:expand_text(services.translate("You daydream about succulent, pale golden gel, sweet but light.")), "info")
        if H.char_val_extra(H.u(ctx), "focus") > 40 then
            H.set_char_val_extra(H.u(ctx), "focus", 1, "-=")
        end
        return true
    end
    return false
    end

    COND["EOC_MUTE_BEAK_LOSE_2"] = function(ctx)
        return not (H.char_has_any_trait(H.u(ctx), { "BEAK_HUM", "BEAK_PECK" }))
    end

    EOC["EOC_MUTE_BEAK_LOSE_2"] = function(ctx)
    if not (H.char_has_any_trait(H.u(ctx), { "BEAK_HUM", "BEAK_PECK" })) then
        do local _g = H.safe_id('recipe', "prac_unmute_bird"); if H.u(ctx) and _g then services.recipes.forget(H.u(ctx), _g) end end
        do local _g = H.safe_id('recipe', "prac_unmute_ceph"); if H.u(ctx) and _g then services.recipes.forget(H.u(ctx), _g) end end
        H.lose_trait(H.u(ctx), "MUTE_BIRD")
        H.lose_trait(H.u(ctx), "MUTE_BIRD_OK")
        H.lose_trait(H.u(ctx), "MUTE_CEPH")
        H.lose_trait(H.u(ctx), "MUTE_CEPH_OK")
        H.set_var("actor", H.u(ctx), ctx, "progress_unmute_bird", 0)
        H.set_var("actor", H.u(ctx), ctx, "progress_unmute_ceph", 0)
        services.messages.add(ctx:expand_text(services.translate("You grasp at the base of your beak and feel the familiar contours of your old mouth.  You give it a try and your voice sounds almost like before.")), "neutral")
        return true
    end
    return false
    end

    COND["EOC_MUTE_BIRD_GAIN"] = function(ctx)
        return ("BEAK" == (H.var_str("context", nil, ctx, "trait", ""))) and (H.char_vitamin(H.u(ctx), "mutagen_bird") > H.char_vitamin(H.u(ctx), "mutagen_cephalopod"))
    end

    EOC["EOC_MUTE_BIRD_GAIN"] = function(ctx)
    if ("BEAK" == (H.var_str("context", nil, ctx, "trait", ""))) and (H.char_vitamin(H.u(ctx), "mutagen_bird") > H.char_vitamin(H.u(ctx), "mutagen_cephalopod")) then
        H.learn_recipe(H.u(ctx), "prac_unmute_bird")
        do local _g = H.safe_id('mutation', "MUTE_BIRD"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        return true
    end
    return false
    end

    COND["EOC_MUTE_BIRD_START"] = function(ctx)
        return (H.u(ctx) ~= nil and services.characters.has_profession(H.u(ctx), "mutant_patient_bird").value == true)
    end

    EOC["EOC_MUTE_BIRD_START"] = function(ctx)
    if H.u(ctx) ~= nil and services.characters.has_profession(H.u(ctx), "mutant_patient_bird").value == true then
        H.learn_recipe(H.u(ctx), "prac_unmute_bird")
        return true
    end
    return false
    end

    COND["EOC_MUTE_CEPHALOPOD_GAIN"] = function(ctx)
        return ("BEAK" == (H.var_str("context", nil, ctx, "trait", ""))) and (H.char_vitamin(H.u(ctx), "mutagen_bird") < H.char_vitamin(H.u(ctx), "mutagen_cephalopod"))
    end

    EOC["EOC_MUTE_CEPHALOPOD_GAIN"] = function(ctx)
    if ("BEAK" == (H.var_str("context", nil, ctx, "trait", ""))) and (H.char_vitamin(H.u(ctx), "mutagen_bird") < H.char_vitamin(H.u(ctx), "mutagen_cephalopod")) then
        H.learn_recipe(H.u(ctx), "prac_unmute_ceph")
        do local _g = H.safe_id('mutation', "MUTE_CEPH"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        return true
    end
    return false
    end

    COND["EOC_MUTE_CEPHALOPOD_START"] = function(ctx)
        return (H.u(ctx) ~= nil and services.characters.has_profession(H.u(ctx), "mutant_patient_cephalopod").value == true)
    end

    EOC["EOC_MUTE_CEPHALOPOD_START"] = function(ctx)
    if H.u(ctx) ~= nil and services.characters.has_profession(H.u(ctx), "mutant_patient_cephalopod").value == true then
        H.learn_recipe(H.u(ctx), "prac_unmute_ceph")
        return true
    end
    return false
    end

    COND["EOC_MUTE_DEXTEROUS_PAWS_GAIN"] = function(ctx)
        return ("PAWS_LITTLE" == (H.var_str("context", nil, ctx, "trait", ""))) or ("PAWS_RAT" == (H.var_str("context", nil, ctx, "trait", "")))
    end

    EOC["EOC_MUTE_DEXTEROUS_PAWS_GAIN"] = function(ctx)
    if ("PAWS_LITTLE" == (H.var_str("context", nil, ctx, "trait", ""))) or ("PAWS_RAT" == (H.var_str("context", nil, ctx, "trait", ""))) then
        H.learn_recipe(H.u(ctx), "prac_dextrous_paws")
        return true
    end
    return false
    end

    COND["EOC_MUTE_GASTROPOD_GAIN"] = function(ctx)
        return ("GASTROPOD_EXTREMITY2" == (H.var_str("context", nil, ctx, "trait", ""))) and (not (H.char_has_trait(H.u(ctx), "MUTE_GASTROPOD_OK") == 1)) and (not (H.char_has_trait(H.u(ctx), "MUTE_GASTROPOD") == 1))
    end

    EOC["EOC_MUTE_GASTROPOD_GAIN"] = function(ctx)
    if ("GASTROPOD_EXTREMITY2" == (H.var_str("context", nil, ctx, "trait", ""))) and (not (H.char_has_trait(H.u(ctx), "MUTE_GASTROPOD_OK") == 1)) and (not (H.char_has_trait(H.u(ctx), "MUTE_GASTROPOD") == 1)) then
        H.learn_recipe(H.u(ctx), "prac_unmute_gastropod")
        do local _g = H.safe_id('mutation', "MUTE_GASTROPOD"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        return true
    end
    return false
    end

    COND["EOC_MUTE_GASTROPOD_LOSE_2"] = function(ctx)
        return (not (H.char_has_trait(H.u(ctx), "GASTROPOD_EXTREMITY3") == 1)) and (not (H.char_has_trait(H.u(ctx), "GASTROPOD_EXTREMITY_2") == 1))
    end

    EOC["EOC_MUTE_GASTROPOD_LOSE_2"] = function(ctx)
    if (not (H.char_has_trait(H.u(ctx), "GASTROPOD_EXTREMITY3") == 1)) and (not (H.char_has_trait(H.u(ctx), "GASTROPOD_EXTREMITY_2") == 1)) then
        do local _g = H.safe_id('recipe', "prac_unmute_gastropod"); if H.u(ctx) and _g then services.recipes.forget(H.u(ctx), _g) end end
        H.lose_trait(H.u(ctx), "MUTE_GASTROPOD")
        H.lose_trait(H.u(ctx), "MUTE_GASTROPOD_OK")
        services.messages.add(ctx:expand_text(services.translate("You cough up a lot of off-color blood, but you swear in your own old voice again afterwards.")), "neutral")
        H.set_var("actor", H.u(ctx), ctx, "progress_unmute_gastropod", 0)
        return true
    end
    return false
    end

    COND["EOC_MUTE_INSECT_GAIN"] = function(ctx)
        return ("PROBOSCIS" == (H.var_str("context", nil, ctx, "trait", "")))
    end

    EOC["EOC_MUTE_INSECT_GAIN"] = function(ctx)
    if "PROBOSCIS" == (H.var_str("context", nil, ctx, "trait", "")) then
        H.learn_recipe(H.u(ctx), "prac_unmute_insect")
        do local _g = H.safe_id('mutation', "MUTE_INSECT"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        return true
    end
    return false
    end

    COND["EOC_MUTE_INSECT_START"] = function(ctx)
        return (H.u(ctx) ~= nil and services.characters.has_profession(H.u(ctx), "mutant_patient_insect").value == true)
    end

    EOC["EOC_MUTE_INSECT_START"] = function(ctx)
    if H.u(ctx) ~= nil and services.characters.has_profession(H.u(ctx), "mutant_patient_insect").value == true then
        H.learn_recipe(H.u(ctx), "prac_unmute_insect")
        return true
    end
    return false
    end

    COND["EOC_MUTE_SLIME_GAIN"] = function(ctx)
        return ("AMORPHOUS" == (H.var_str("context", nil, ctx, "trait", "")))
    end

    EOC["EOC_MUTE_SLIME_GAIN"] = function(ctx)
    if "AMORPHOUS" == (H.var_str("context", nil, ctx, "trait", "")) then
        H.learn_recipe(H.u(ctx), "prac_unmute_slime")
        do local _g = H.safe_id('mutation', "MUTE_SLIME"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        return true
    end
    return false
    end

    EOC["EOC_NONE"] = function(ctx)
    return true
    end

    COND["EOC_PRE_THRESHOLD_SPIDER_SLEEP_MUTATION"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "WEB_WALKER") == 1) and (not (H.char_has_trait(H.u(ctx), "WEB_SPINNER") == 1)) and (not (H.char_has_trait(H.u(ctx), "WEB_WEAVER") == 1)) and (H.field_strength(H.u(ctx), "fd_web", nil) < 3)
    end

    EOC["EOC_PRE_THRESHOLD_SPIDER_SLEEP_MUTATION"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "WEB_WALKER") == 1) and (not (H.char_has_trait(H.u(ctx), "WEB_SPINNER") == 1)) and (not (H.char_has_trait(H.u(ctx), "WEB_WEAVER") == 1)) and (H.field_strength(H.u(ctx), "fd_web", nil) < 3) then
        do local _p, _g = (H.creature_snap(H.u(ctx)) or {}).position, H.safe_id('terrain_furniture_transform', "spider_clear_webs"); if _p and _g then services.world.transform_radius(_p, 0, _g, nil) end end
        return true
    end
    return false
    end

    EOC["EOC_QUADRAPHRACT_DIES"] = function(ctx)
    H.set_var("context", nil, ctx, "uid", H.var_num(H.npc(ctx), "quad_uid"))
    do local _cs = H.creature_snap(H.u(ctx)); if _cs then local _mr = services.monsters.nearby(_cs.position, 20, { H.safe_id('monster', "mon_yrax_quadraphract_leg") }); for _, _m in ipairs((_mr.ok and _mr.value) or {}) do for _, _eid in ipairs({ "quadraphract_leg_dies" }) do H.run_eoc(_eid, ctx, nil, _m, ctx.u) end end end end
    return true
    end

    EOC["EOC_QUADRAPHRACT_HURT"] = function(ctx)
    H.set_var("context", nil, ctx, "uid", H.var_num(H.npc(ctx), "quad_id"))
    do local _cs = H.creature_snap(H.u(ctx)); if _cs then local _mr = services.monsters.nearby(_cs.position, 60, { H.safe_id('monster', "mon_yrax_quadraphract") }); for _, _m in ipairs((_mr.ok and _mr.value) or {}) do for _, _eid in ipairs({ "quadraphract_leg_hurt" }) do H.run_eoc(_eid, ctx, nil, _m, ctx.u) end end end end
    return true
    end

    COND["EOC_RADIATION_MUTATION"] = function(ctx)
        return H.u(ctx) ~= nil
    end

    EOC["EOC_RADIATION_MUTATION"] = function(ctx)
    if H.u(ctx) ~= nil then
        H.set_var("context", nil, ctx, "radiation_mutation_category", ctx:expand_text("<radiation_category>"))
        do local _g = H.safe_id('mutation_category', H.var_str("context", nil, ctx, "radiation_mutation_category", "")); if H.u(ctx) and _g then services.mutations.mutate_category(H.u(ctx), _g, false, true) end end
        return true
    end
    return false
    end

    COND["EOC_beard_growth_tracking"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "natural_beard_growth") == 1
    end

    EOC["EOC_beard_growth_tracking"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "natural_beard_growth") == 1 then
        if H.char_has_trait(H.u(ctx), "FACIAL_HAIR_NONE") == 1 then
            H.lose_trait(H.u(ctx), "FACIAL_HAIR_NONE")
            do local _g = H.safe_id('mutation', "FACIAL_HAIR_NECKBEARD"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        else
            if (H.char_has_trait(H.u(ctx), "FACIAL_HAIR_NECKBEARD") == 1) or (H.char_has_trait(H.u(ctx), "FACIAL_HAIR_SIDEBURNS") == 1) or (H.char_has_trait(H.u(ctx), "FACIAL_HAIR_SOUL_PATCH") == 1) or (H.char_has_trait(H.u(ctx), "FACIAL_HAIR_CHIN_STRIP") == 1) then
                H.lose_trait(H.u(ctx), "FACIAL_HAIR_NECKBEARD")
                H.lose_trait(H.u(ctx), "FACIAL_HAIR_SIDEBURNS")
                H.lose_trait(H.u(ctx), "FACIAL_HAIR_SOUL_PATCH")
                H.lose_trait(H.u(ctx), "FACIAL_HAIR_CHIN_STRIP")
                do local _g = H.safe_id('mutation', "FACIAL_HAIR_3DAYSTUBBLE"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
            else
                if (H.char_has_trait(H.u(ctx), "FACIAL_HAIR_3DAYSTUBBLE") == 1) or (H.char_has_trait(H.u(ctx), "FACIAL_HAIR_TOOTHBRUSH") == 1) or (H.char_has_trait(H.u(ctx), "FACIAL_HAIR_CHIN_STRAP") == 1) or (H.char_has_trait(H.u(ctx), "FACIAL_HAIR_MUSTACHE") == 1) or (H.char_has_trait(H.u(ctx), "FACIAL_HAIR_NECKBEARD") == 1) or (H.char_has_trait(H.u(ctx), "FACIAL_HAIR_WALRUS") == 1) or (H.char_has_trait(H.u(ctx), "FACIAL_HAIR_ZAPPA") == 1) then
                    H.lose_trait(H.u(ctx), "FACIAL_HAIR_3DAYSTUBBLE")
                    H.lose_trait(H.u(ctx), "FACIAL_HAIR_TOOTHBRUSH")
                    H.lose_trait(H.u(ctx), "FACIAL_HAIR_CHIN_STRAP")
                    H.lose_trait(H.u(ctx), "FACIAL_HAIR_MUSTACHE")
                    H.lose_trait(H.u(ctx), "FACIAL_HAIR_NECKBEARD")
                    H.lose_trait(H.u(ctx), "FACIAL_HAIR_WALRUS")
                    H.lose_trait(H.u(ctx), "FACIAL_HAIR_ZAPPA")
                    do local _g = H.safe_id('mutation', "FACIAL_HAIR_GOATEE"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
                else
                    if (H.char_has_trait(H.u(ctx), "FACIAL_HAIR_GOATEE") == 1) or (H.char_has_trait(H.u(ctx), "FACIAL_HAIR_CIRCLE") == 1) or (H.char_has_trait(H.u(ctx), "FACIAL_HAIR_SHORTBOXED") == 1) or (H.char_has_trait(H.u(ctx), "FACIAL_HAIR_HORSESHOE") == 1) or (H.char_has_trait(H.u(ctx), "FACIAL_HAIR_MUTTONCHOPS") == 1) or (H.char_has_trait(H.u(ctx), "FACIAL_HAIR_GUNSLINGER") == 1) or (H.char_has_trait(H.u(ctx), "FACIAL_HAIR_CHIN_CURTAIN") == 1) or (H.char_has_trait(H.u(ctx), "FACIAL_HAIR_HANDLEBAR") == 1) or (H.char_has_trait(H.u(ctx), "FACIAL_HAIR_VANDYKE") == 1) then
                        H.lose_trait(H.u(ctx), "FACIAL_HAIR_GOATEE")
                        H.lose_trait(H.u(ctx), "FACIAL_HAIR_CIRCLE")
                        H.lose_trait(H.u(ctx), "FACIAL_HAIR_SHORTBOXED")
                        H.lose_trait(H.u(ctx), "FACIAL_HAIR_HORSESHOE")
                        H.lose_trait(H.u(ctx), "FACIAL_HAIR_MUTTONCHOPS")
                        H.lose_trait(H.u(ctx), "FACIAL_HAIR_GUNSLINGER")
                        H.lose_trait(H.u(ctx), "FACIAL_HAIR_CHIN_CURTAIN")
                        H.lose_trait(H.u(ctx), "FACIAL_HAIR_HANDLEBAR")
                        H.lose_trait(H.u(ctx), "FACIAL_HAIR_VANDYKE")
                        do local _g = H.safe_id('mutation', "FACIAL_HAIR_BEARD"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
                    else
                        if (H.char_has_trait(H.u(ctx), "FACIAL_HAIR_BEARD") == 1) or (H.char_has_trait(H.u(ctx), "FACIAL_HAIR_ANCHOR") == 1) or (H.char_has_trait(H.u(ctx), "FACIAL_HAIR_ROYALE") == 1) then
                            H.lose_trait(H.u(ctx), "FACIAL_HAIR_BEARD")
                            H.lose_trait(H.u(ctx), "FACIAL_HAIR_ANCHOR")
                            H.lose_trait(H.u(ctx), "FACIAL_HAIR_ROYALE")
                            do local _g = H.safe_id('mutation', "FACIAL_HAIR_SHENANDOAH"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
                        else
                            if H.char_has_trait(H.u(ctx), "FACIAL_HAIR_SHENANDOAH") == 1 then
                                H.lose_trait(H.u(ctx), "FACIAL_HAIR_SHENANDOAH")
                                do local _g = H.safe_id('mutation', "FACIAL_HAIR_BEARD_LONG"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
                            else
                                if H.char_has_trait(H.u(ctx), "FACIAL_HAIR_BEARD_LONG") == 1 then
                                    H.lose_trait(H.u(ctx), "FACIAL_HAIR_BEARD_LONG")
                                    do local _g = H.safe_id('mutation', "FACIAL_HAIR_BEARD_VERY_LONG"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
                                end
                            end
                        end
                    end
                end
            end
        end
        return true
    end
    return false
    end

    EOC["EOC_bio_blood_filter"] = function(ctx)
    if H.has_effect(H.u(ctx), "adrenaline") then
        do local _eg = H.safe_id('effect', "adrenaline"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.eoc_add_effect(H.u(ctx), "adrenaline", 150, nil, nil, nil)
    end
    if H.has_effect(H.u(ctx), "meth") then
        do local _eg = H.safe_id('effect', "meth"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.eoc_add_effect(H.u(ctx), "meth", 200, nil, nil, nil)
    end
    do local _eg = H.safe_id('effect', "fungus"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "dermatik"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "bloodworms"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "tetanus"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "poison"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "badpoison"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "pkill1_generic"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "pkill1_acetaminophen"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "pkill1_nsaid"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "pkill2"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "pkill3"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "pkill_l"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "drunk"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "cig"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "high"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "hallu"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "visuals"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "pblue"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "iodine"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "datura"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "took_xanax"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "took_prozac"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "took_prozac_bad"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "took_flumed"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "antifungal"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "venom_weaken"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "venom_dmg"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "paralyzepoison"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    H.set_char_val_extra(H.u(ctx), "pkill", 0, "=")
    H.set_char_val_extra(H.u(ctx), "stim", 0, "=")
    local _u2 = H.u(ctx)
    if _u2 then services.characters.adjust(_u2, { moves = -math.floor((1) * 100) }) end
    return true
    end

    COND["EOC_bio_hydraulics_act"] = function(ctx)
        return H.has_effect(H.u(ctx), "bio_hydraulics_eff")
    end

    EOC["EOC_bio_hydraulics_act"] = function(ctx)
    if H.has_effect(H.u(ctx), "bio_hydraulics_eff") then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then services.sound.emit(_p, 19, "activity", ctx:expand_text(services.translate("HISISSS!")), false) end end
        do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_bio_hydraulics_act", nil) end end
        return true
    end
    return false
    end

    EOC["EOC_bio_hydraulics_activated"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "bio_hydraulics_strength_adjustment", (((H.char_snap(H.u(ctx)) or {}).stats or {}).strength or 0))
    H.eoc_add_effect(H.u(ctx), "effect_bio_hydraulics_active", -1, nil, nil, nil)
    return true
    end

    EOC["EOC_bio_hydraulics_deactivated"] = function(ctx)
    do local _eg = H.safe_id('effect', "effect_bio_hydraulics_active"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    return true
    end

    EOC["EOC_bio_nl_blood_factory"] = function(ctx)
    if H.char_vitamin(H.u(ctx), "redcells") < (-1) then
        do local _a, _v = H.u(ctx), "redcells"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 2; local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a = H.u(ctx); if _a then if "-=" == '=' then services.needs.set_calories(_a, math.floor(2 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 2; local _d = ("-=" == '+=') and _nxt or (("-=" == '-=') and -_nxt or (("-=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), false) end end end
    end
    if H.char_vitamin(H.u(ctx), "blood") < (-1) then
        do local _a, _v = H.u(ctx), "blood"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 2; local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a = H.u(ctx); if _a then if "-=" == '=' then services.needs.set_calories(_a, math.floor(2 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 2; local _d = ("-=" == '+=') and _nxt or (("-=" == '-=') and -_nxt or (("-=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), false) end end end
    end
    return true
    end

    EOC["EOC_bio_nl_dimensional_anchor"] = function(ctx)
    H.eoc_spawn_item(H.u(ctx), "integrated_nl_dimensional_anchor", 1, false, true, nil)
    return true
    end

    EOC["EOC_bio_nl_dimensional_anchor_removal"] = function(ctx)
    do local g = H.safe_id('item', "integrated_nl_dimensional_anchor"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
    return true
    end

    COND["EOC_cellar_spider_leg"] = function(ctx)
        return (services.random.native_probability(1, (2))) == true
    end

    EOC["EOC_cellar_spider_leg"] = function(ctx)
    if services.random.native_probability(1, (2)) then
        do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_spider_cellar_leg") or H.safe_id('monster_group', "mon_spider_cellar_leg"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = math.floor(services.random.native_int(1, 4)), min_radius = 1, max_radius = 3 }); 
            if _sr.ok and _sr.value and (_sr.value.spawned or 0) > 0 then services.messages.add(ctx:expand_text(services.translate("The maimed leg wriggles loose!")), 'warning') end
        end end
        do local _eg = H.safe_id('effect', "maimed_leg"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    COND["EOC_dermatik_visible_INIT"] = function(ctx)
        return ("dermatik" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["EOC_dermatik_visible_INIT"] = function(ctx)
    if "dermatik" == (H.var_str("context", nil, ctx, "effect", "")) then
        H.copy_var("context", nil, "bodypart", "global", nil, "IMPREGNATED_BODYPART", ctx)
        return true
    end
    return false
    end

    COND["EOC_ink_gland_ink_cleanup"] = function(ctx)
        return (H.has_effect(H.u(ctx), "ink_gland_ink")) and ("INK_GLANDS" == (H.var_str("context", nil, ctx, "trait", "")))
    end

    EOC["EOC_ink_gland_ink_cleanup"] = function(ctx)
    if (H.has_effect(H.u(ctx), "ink_gland_ink")) and ("INK_GLANDS" == (H.var_str("context", nil, ctx, "trait", ""))) then
        do local _eg = H.safe_id('effect', "ink_gland_ink"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    COND["EOC_ink_gland_recharge_timer"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "INK_GLANDS") == 1) and (not (H.has_effect(H.u(ctx), "ink_gland_ink", nil, 4))) and ((((H.char_snap(H.u(ctx)) or {}).needs or {}).kcal_percent or 0) > 33) and (H.char_val_extra(H.u(ctx), "instant_thirst") < 240)
    end

    EOC["EOC_ink_gland_recharge_timer"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "INK_GLANDS") == 1) and (not (H.has_effect(H.u(ctx), "ink_gland_ink", nil, 4))) and ((((H.char_snap(H.u(ctx)) or {}).needs or {}).kcal_percent or 0) > 33) and (H.char_val_extra(H.u(ctx), "instant_thirst") < 240) then
        do local _a = H.u(ctx); if _a then if "-=" == '=' then services.needs.set_calories(_a, math.floor(47 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 47; local _d = ("-=" == '+=') and _nxt or (("-=" == '-=') and -_nxt or (("-=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), false) end end end
        H.set_char_val_extra(H.u(ctx), "thirst", 4, "+=")
        H.eoc_add_effect(H.u(ctx), "ink_gland_ink", -1, nil, (H.creature_effect_intensity(H.u(ctx), "ink_gland_ink") + 1), nil)
        return true
    end
    return false
    end

    EOC["EOC_insect_wings_shutoff"] = function(ctx)
    return true
    end

    COND["apply_hair_dye"] = function(ctx)
        return (H.var_exists('context', nil, ctx, "color_id")) == true
    end

    eoc_apply_hair_dye = function(ctx)
    if H.var_exists('context', nil, ctx, "color_id") then
        if H.char_has_trait(H.u(ctx), "hair_buzzcut") == 1 then
            H.lose_trait(H.u(ctx), "hair_buzzcut")
            do local _g = H.safe_id('mutation', "hair_buzzcut"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, H.var_str("context", nil, ctx, "color_id", "")) end end
        else
            if H.char_has_trait(H.u(ctx), "hair_crewcut") == 1 then
                H.lose_trait(H.u(ctx), "hair_crewcut")
                do local _g = H.safe_id('mutation', "hair_crewcut"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, H.var_str("context", nil, ctx, "color_id", "")) end end
            else
                if H.char_has_trait(H.u(ctx), "hair_short") == 1 then
                    H.lose_trait(H.u(ctx), "hair_short")
                    do local _g = H.safe_id('mutation', "hair_short"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, H.var_str("context", nil, ctx, "color_id", "")) end end
                else
                    if H.char_has_trait(H.u(ctx), "hair_short_no_fringe") == 1 then
                        H.lose_trait(H.u(ctx), "hair_short_no_fringe")
                        do local _g = H.safe_id('mutation', "hair_short_no_fringe"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, H.var_str("context", nil, ctx, "color_id", "")) end end
                    else
                        if H.char_has_trait(H.u(ctx), "hair_short_over_eye") == 1 then
                            H.lose_trait(H.u(ctx), "hair_short_over_eye")
                            do local _g = H.safe_id('mutation', "hair_short_over_eye"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, H.var_str("context", nil, ctx, "color_id", "")) end end
                        else
                            if H.char_has_trait(H.u(ctx), "hair_medium") == 1 then
                                H.lose_trait(H.u(ctx), "hair_medium")
                                do local _g = H.safe_id('mutation', "hair_medium"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, H.var_str("context", nil, ctx, "color_id", "")) end end
                            else
                                if H.char_has_trait(H.u(ctx), "hair_mohawk") == 1 then
                                    H.lose_trait(H.u(ctx), "hair_mohawk")
                                    do local _g = H.safe_id('mutation', "hair_mohawk"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, H.var_str("context", nil, ctx, "color_id", "")) end end
                                else
                                    if H.char_has_trait(H.u(ctx), "hair_long") == 1 then
                                        H.lose_trait(H.u(ctx), "hair_long")
                                        do local _g = H.safe_id('mutation', "hair_long"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, H.var_str("context", nil, ctx, "color_id", "")) end end
                                    else
                                        if H.char_has_trait(H.u(ctx), "hair_long_mohawk") == 1 then
                                            H.lose_trait(H.u(ctx), "hair_long_mohawk")
                                            do local _g = H.safe_id('mutation', "hair_long_mohawk"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, H.var_str("context", nil, ctx, "color_id", "")) end end
                                        else
                                            if H.char_has_trait(H.u(ctx), "hair_mullet") == 1 then
                                                H.lose_trait(H.u(ctx), "hair_mullet")
                                                do local _g = H.safe_id('mutation', "hair_mullet"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, H.var_str("context", nil, ctx, "color_id", "")) end end
                                            else
                                                if H.char_has_trait(H.u(ctx), "hair_long_over_eye") == 1 then
                                                    H.lose_trait(H.u(ctx), "hair_long_over_eye")
                                                    do local _g = H.safe_id('mutation', "hair_long_over_eye"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, H.var_str("context", nil, ctx, "color_id", "")) end end
                                                else
                                                    if H.char_has_trait(H.u(ctx), "hair_messy") == 1 then
                                                        H.lose_trait(H.u(ctx), "hair_messy")
                                                        do local _g = H.safe_id('mutation', "hair_messy"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, H.var_str("context", nil, ctx, "color_id", "")) end end
                                                    else
                                                        if H.char_has_trait(H.u(ctx), "hair_very_long") == 1 then
                                                            H.lose_trait(H.u(ctx), "hair_very_long")
                                                            do local _g = H.safe_id('mutation', "hair_very_long"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, H.var_str("context", nil, ctx, "color_id", "")) end end
                                                        else
                                                            if H.char_has_trait(H.u(ctx), "hair_extremely_long") == 1 then
                                                                H.lose_trait(H.u(ctx), "hair_extremely_long")
                                                                do local _g = H.safe_id('mutation', "hair_extremely_long"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, H.var_str("context", nil, ctx, "color_id", "")) end end
                                                            else
                                                                if H.char_has_trait(H.u(ctx), "hair_body_length") == 1 then
                                                                    H.lose_trait(H.u(ctx), "hair_body_length")
                                                                    do local _g = H.safe_id('mutation', "hair_body_length"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, H.var_str("context", nil, ctx, "color_id", "")) end end
                                                                end
                                                            end
                                                        end
                                                    end
                                                end
                                            end
                                        end
                                    end
                                end
                            end
                        end
                    end
                end
            end
        end
        return true
    end
    return false
    end
    EOC["apply_hair_dye"] = eoc_apply_hair_dye

    COND["assign_random_natural_hair_color"] = function(ctx)
        return not (H.char_has_any_trait(H.u(ctx), { "natural_hair_color_black", "natural_hair_color_blond", "natural_hair_color_brown", "natural_hair_color_gray", "natural_hair_color_red", "natural_hair_color_white" }))
    end

    eoc_assign_random_natural_hair_color = function(ctx)
    if not (H.char_has_any_trait(H.u(ctx), { "natural_hair_color_black", "natural_hair_color_blond", "natural_hair_color_brown", "natural_hair_color_gray", "natural_hair_color_red", "natural_hair_color_white" })) then
        do
            local _ids, _wts = {}, {}
            table.insert(_ids, "black_hair"); table.insert(_wts, math.max(0, 1))
            table.insert(_ids, "blond_hair"); table.insert(_wts, math.max(0, 1))
            table.insert(_ids, "brown_hair"); table.insert(_wts, math.max(0, 1))
            table.insert(_ids, "gray_hair"); table.insert(_wts, math.max(0, 1))
            table.insert(_ids, "white_hair"); table.insert(_wts, math.max(0, 1))
            table.insert(_ids, "red_hair"); table.insert(_wts, math.max(0, 1))
            local _wi = services.random.weighted_index(_wts)
            if _wi and _ids[_wi] then H.run_eoc(_ids[_wi], ctx) end
        end
        return true
    end
    return false
    end
    EOC["assign_random_natural_hair_color"] = eoc_assign_random_natural_hair_color

    COND["avatar_sees_quadraphract_setup"] = function(ctx)
        return H.u(ctx) ~= nil and services.creatures.player_can_see(H.u(ctx)).value == true
    end

    eoc_avatar_sees_quadraphract_setup = function(ctx)
    if H.u(ctx) ~= nil and services.creatures.player_can_see(H.u(ctx)).value == true then
        services.messages.add(ctx:expand_text(services.translate("You see the alien construct unfold itself in a single graceful motion.")), "neutral")
        return true
    end
    return false
    end
    EOC["avatar_sees_quadraphract_setup"] = eoc_avatar_sees_quadraphract_setup

    COND["avatar_sees_quadraphract_smoke"] = function(ctx)
        return H.u(ctx) ~= nil and services.creatures.player_can_see(H.u(ctx)).value == true
    end

    eoc_avatar_sees_quadraphract_smoke = function(ctx)
    if H.u(ctx) ~= nil and services.creatures.player_can_see(H.u(ctx)).value == true then
        services.messages.add(ctx:expand_text(services.translate("Several bomblets are expelled from the quadraphract's crown!")), "neutral")
        return true
    end
    return false
    end
    EOC["avatar_sees_quadraphract_smoke"] = eoc_avatar_sees_quadraphract_smoke

    COND["barber_beard"] = function(ctx)
        return (not (H.char_has_trait(H.u(ctx), "EXODII_BODY_1") == 1)) and (not (H.char_has_trait(H.u(ctx), "EXODII_BODY_1b") == 1)) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmlens")))
    end

    EOC["barber_beard"] = function(ctx)
    if (not (H.char_has_trait(H.u(ctx), "EXODII_BODY_1") == 1)) and (not (H.char_has_trait(H.u(ctx), "EXODII_BODY_1b") == 1)) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmlens"))) then
        if H.u(ctx) then services.characters.open_topic(H.u(ctx), "TALK_CUT_YOUR_BEARD") end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You don't have any hair to style!")), "neutral")
        return false
    end
    end

    COND["barber_hair"] = function(ctx)
        return (not (H.char_has_trait(H.u(ctx), "EXODII_BODY_1") == 1)) and (not (H.char_has_trait(H.u(ctx), "EXODII_BODY_1b") == 1)) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmlens")))
    end

    EOC["barber_hair"] = function(ctx)
    if (not (H.char_has_trait(H.u(ctx), "EXODII_BODY_1") == 1)) and (not (H.char_has_trait(H.u(ctx), "EXODII_BODY_1b") == 1)) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmlens"))) then
        if H.u(ctx) then services.characters.open_topic(H.u(ctx), "TALK_CUT_YOUR_HAIR") end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You don't have any hair to style!")), "neutral")
        return false
    end
    end

    COND["barber_hair_and_beard"] = function(ctx)
        return (not (H.char_has_trait(H.u(ctx), "EXODII_BODY_1") == 1)) and (not (H.char_has_trait(H.u(ctx), "EXODII_BODY_1b") == 1)) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmlens")))
    end

    EOC["barber_hair_and_beard"] = function(ctx)
    if (not (H.char_has_trait(H.u(ctx), "EXODII_BODY_1") == 1)) and (not (H.char_has_trait(H.u(ctx), "EXODII_BODY_1b") == 1)) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmlens"))) then
        if H.u(ctx) then services.characters.open_topic(H.u(ctx), "TALK_CUT_HAIR_OR_BEARD") end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You don't have any hair to style!")), "neutral")
        return false
    end
    end

    EOC["bio_barber_beard"] = function(ctx)
    if H.u(ctx) then services.characters.open_topic(H.u(ctx), "TALK_BIO_ADJUST_YOUR_BEARD") end
    return true
    end

    EOC["bio_barber_hair"] = function(ctx)
    if H.u(ctx) then services.characters.open_topic(H.u(ctx), "TALK_BIO_ADJUST_YOUR_HAIR") end
    return true
    end

    COND["bio_change_hair_color"] = function(ctx)
        return (H.var_exists('context', nil, ctx, "color_id")) == true
    end

    eoc_bio_change_hair_color = function(ctx)
    if H.var_exists('context', nil, ctx, "color_id") then
        if H.char_has_trait(H.u(ctx), "artificial_hair_buzzcut") == 1 then
            H.lose_trait(H.u(ctx), "artificial_hair_buzzcut")
            do local _g = H.safe_id('mutation', "artificial_hair_buzzcut"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, H.var_str("context", nil, ctx, "color_id", "")) end end
        else
            if H.char_has_trait(H.u(ctx), "artificial_hair_crewcut") == 1 then
                H.lose_trait(H.u(ctx), "artificial_hair_crewcut")
                do local _g = H.safe_id('mutation', "artificial_hair_crewcut"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, H.var_str("context", nil, ctx, "color_id", "")) end end
            else
                if H.char_has_trait(H.u(ctx), "artificial_hair_short") == 1 then
                    H.lose_trait(H.u(ctx), "artificial_hair_short")
                    do local _g = H.safe_id('mutation', "artificial_hair_short"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, H.var_str("context", nil, ctx, "color_id", "")) end end
                else
                    if H.char_has_trait(H.u(ctx), "artificial_hair_short_no_fringe") == 1 then
                        H.lose_trait(H.u(ctx), "artificial_hair_short_no_fringe")
                        do local _g = H.safe_id('mutation', "artificial_hair_short_no_fringe"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, H.var_str("context", nil, ctx, "color_id", "")) end end
                    else
                        if H.char_has_trait(H.u(ctx), "artificial_hair_short_over_eye") == 1 then
                            H.lose_trait(H.u(ctx), "artificial_hair_short_over_eye")
                            do local _g = H.safe_id('mutation', "artificial_hair_short_over_eye"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, H.var_str("context", nil, ctx, "color_id", "")) end end
                        else
                            if H.char_has_trait(H.u(ctx), "artificial_hair_medium") == 1 then
                                H.lose_trait(H.u(ctx), "artificial_hair_medium")
                                do local _g = H.safe_id('mutation', "artificial_hair_medium"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, H.var_str("context", nil, ctx, "color_id", "")) end end
                            else
                                if H.char_has_trait(H.u(ctx), "artificial_hair_mohawk") == 1 then
                                    H.lose_trait(H.u(ctx), "artificial_hair_mohawk")
                                    do local _g = H.safe_id('mutation', "artificial_hair_mohawk"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, H.var_str("context", nil, ctx, "color_id", "")) end end
                                else
                                    if H.char_has_trait(H.u(ctx), "artificial_hair_long") == 1 then
                                        H.lose_trait(H.u(ctx), "artificial_hair_long")
                                        do local _g = H.safe_id('mutation', "artificial_hair_long"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, H.var_str("context", nil, ctx, "color_id", "")) end end
                                    else
                                        if H.char_has_trait(H.u(ctx), "artificial_hair_long_mohawk") == 1 then
                                            H.lose_trait(H.u(ctx), "artificial_hair_long_mohawk")
                                            do local _g = H.safe_id('mutation', "artificial_hair_long_mohawk"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, H.var_str("context", nil, ctx, "color_id", "")) end end
                                        else
                                            if H.char_has_trait(H.u(ctx), "artificial_hair_mullet") == 1 then
                                                H.lose_trait(H.u(ctx), "artificial_hair_mullet")
                                                do local _g = H.safe_id('mutation', "artificial_hair_mullet"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, H.var_str("context", nil, ctx, "color_id", "")) end end
                                            else
                                                if H.char_has_trait(H.u(ctx), "artificial_hair_long_over_eye") == 1 then
                                                    H.lose_trait(H.u(ctx), "artificial_hair_long_over_eye")
                                                    do local _g = H.safe_id('mutation', "artificial_hair_long_over_eye"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, H.var_str("context", nil, ctx, "color_id", "")) end end
                                                else
                                                    if H.char_has_trait(H.u(ctx), "artificial_hair_messy") == 1 then
                                                        H.lose_trait(H.u(ctx), "artificial_hair_messy")
                                                        do local _g = H.safe_id('mutation', "artificial_hair_messy"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, H.var_str("context", nil, ctx, "color_id", "")) end end
                                                    else
                                                        if H.char_has_trait(H.u(ctx), "artificial_hair_very_long") == 1 then
                                                            H.lose_trait(H.u(ctx), "artificial_hair_very_long")
                                                            do local _g = H.safe_id('mutation', "artificial_hair_very_long"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, H.var_str("context", nil, ctx, "color_id", "")) end end
                                                        else
                                                            if H.char_has_trait(H.u(ctx), "artificial_hair_extremely_long") == 1 then
                                                                H.lose_trait(H.u(ctx), "artificial_hair_extremely_long")
                                                                do local _g = H.safe_id('mutation', "artificial_hair_extremely_long"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, H.var_str("context", nil, ctx, "color_id", "")) end end
                                                            else
                                                                if H.char_has_trait(H.u(ctx), "artificial_hair_body_length") == 1 then
                                                                    H.lose_trait(H.u(ctx), "artificial_hair_body_length")
                                                                    do local _g = H.safe_id('mutation', "artificial_hair_body_length"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, H.var_str("context", nil, ctx, "color_id", "")) end end
                                                                end
                                                            end
                                                        end
                                                    end
                                                end
                                            end
                                        end
                                    end
                                end
                            end
                        end
                    end
                end
            end
        end
        return true
    end
    return false
    end
    EOC["bio_change_hair_color"] = eoc_bio_change_hair_color

    COND["bio_drain"] = function(ctx)
        return H.char_has_bionic(H.u(ctx), "bio_drain") and (H.char_bionic_power(H.u(ctx), "power") >= 25000000)
    end

    EOC["bio_drain"] = function(ctx)
    if H.char_has_bionic(H.u(ctx), "bio_drain") and (H.char_bionic_power(H.u(ctx), "power") >= 25000000) then
        services.messages.add(ctx:expand_text(services.translate("Your batteries discharge slightly.")), "bad")
        services.sound.play_if_audible("elec_crackle_low", "bionics", 100)
        H.set_bionic_power(H.u(ctx), 25000000, "-=")
        return true
    end
    return false
    end

    COND["bio_glowy"] = function(ctx)
        return H.char_has_bionic(H.u(ctx), "bio_glowy") and (not (H.has_effect(H.u(ctx), "glowy_led"))) and (H.char_bionic_power(H.u(ctx), "power") >= 1000000)
    end

    EOC["bio_glowy"] = function(ctx)
    if H.char_has_bionic(H.u(ctx), "bio_glowy") and (not (H.has_effect(H.u(ctx), "glowy_led"))) and (H.char_bionic_power(H.u(ctx), "power") >= 1000000) then
        services.messages.add(ctx:expand_text(services.translate("Your malfunctioning bionic starts to glow!")), "bad")
        H.eoc_add_effect(H.u(ctx), "glowy_led", 300, nil, nil, nil)
        H.set_bionic_power(H.u(ctx), 1000000, "-=")
        return true
    end
    return false
    end

    COND["bio_itchy"] = function(ctx)
        return H.char_has_bionic(H.u(ctx), "bio_itchy") and (not (H.has_effect(H.u(ctx), "formication"))) and (not (H.has_effect(H.u(ctx), "narcosis"))) and (not ((H.has_effect(H.u(ctx), "sleep")) and H.char_has_bionic(H.u(ctx), "bio_sleep_shutdown")))
    end

    EOC["bio_itchy"] = function(ctx)
    if H.char_has_bionic(H.u(ctx), "bio_itchy") and (not (H.has_effect(H.u(ctx), "formication"))) and (not (H.has_effect(H.u(ctx), "narcosis"))) and (not ((H.has_effect(H.u(ctx), "sleep")) and H.char_has_bionic(H.u(ctx), "bio_sleep_shutdown"))) then
        services.messages.add(ctx:expand_text(services.translate("Your malfunctioning bionic itches!")), "bad")
        H.eoc_add_effect(H.u(ctx), "formication", 600, "RANDOM", nil, nil)
        return true
    end
    return false
    end

    COND["bio_leaky"] = function(ctx)
        return H.char_has_bionic(H.u(ctx), "bio_leaky")
    end

    EOC["bio_leaky"] = function(ctx)
    if H.char_has_bionic(H.u(ctx), "bio_leaky") then
        H.set_char_health(H.u(ctx), 1, "-=")
        return true
    end
    return false
    end

    COND["bio_noise_deaf"] = function(ctx)
        return ((H.char_snap(H.u(ctx)) or {}).senses or {}).deaf == true
    end

    eoc_bio_noise_deaf = function(ctx)
    if ((H.char_snap(H.u(ctx)) or {}).senses or {}).deaf == true then
        services.messages.add(ctx:expand_text(services.translate("You feel your faulty bionic shuddering.")), "bad")
        services.sound.play_if_audible("elec_blast_muffled", "bionics", 100)
        return true
    end
    return false
    end
    EOC["bio_noise_deaf"] = eoc_bio_noise_deaf

    COND["bio_noise_gasoline"] = function(ctx)
        return (H.char_has_bionic(H.u(ctx), "bio_fuel_cell_gasoline") and services.random.native_probability(1, (900)) and (not (H.has_effect(H.u(ctx), "effect_bio_noise_gasoline_cooldown")))) == true
    end

    EOC["bio_noise_gasoline"] = function(ctx)
    if H.char_has_bionic(H.u(ctx), "bio_fuel_cell_gasoline") and services.random.native_probability(1, (900)) and (not (H.has_effect(H.u(ctx), "effect_bio_noise_gasoline_cooldown"))) then
        H.eoc_add_effect(H.u(ctx), "effect_bio_noise_gasoline_cooldown", 600, nil, nil, nil)
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then services.sound.emit(_p, 15, "movement", ctx:expand_text(services.translate("*ENGINE IDLES*")), false) end end
        return true
    end
    return false
    end

    COND["bio_noise_hearing"] = function(ctx)
        return not (((H.char_snap(H.u(ctx)) or {}).senses or {}).deaf == true)
    end

    eoc_bio_noise_hearing = function(ctx)
    if not (((H.char_snap(H.u(ctx)) or {}).senses or {}).deaf == true) then
        services.messages.add(ctx:expand_text(services.translate("Your faulty bionic emits a crackle of noise!")), "bad")
        services.sound.play_if_audible("elec_blast", "bionics", 100)
        return true
    end
    return false
    end
    EOC["bio_noise_hearing"] = eoc_bio_noise_hearing

    COND["bio_noise_quiet_burn_deaf"] = function(ctx)
        return ((H.char_snap(H.u(ctx)) or {}).senses or {}).deaf == true
    end

    eoc_bio_noise_quiet_burn_deaf = function(ctx)
    if ((H.char_snap(H.u(ctx)) or {}).senses or {}).deaf == true then
        services.messages.add(ctx:expand_text(services.translate("You feel a bubbling inside your body.")), "bad")
        return true
    end
    return false
    end
    EOC["bio_noise_quiet_burn_deaf"] = eoc_bio_noise_quiet_burn_deaf

    COND["bio_noise_quiet_burn_hearing"] = function(ctx)
        return not (((H.char_snap(H.u(ctx)) or {}).senses or {}).deaf == true)
    end

    eoc_bio_noise_quiet_burn_hearing = function(ctx)
    if not (((H.char_snap(H.u(ctx)) or {}).senses or {}).deaf == true) then
        services.messages.add(ctx:expand_text(services.translate("You hear and feel a bubbling inside your body.")), "bad")
        return true
    end
    return false
    end
    EOC["bio_noise_quiet_burn_hearing"] = eoc_bio_noise_quiet_burn_hearing

    COND["bio_noise_quiet_digestive_deaf"] = function(ctx)
        return ((H.char_snap(H.u(ctx)) or {}).senses or {}).deaf == true
    end

    eoc_bio_noise_quiet_digestive_deaf = function(ctx)
    if ((H.char_snap(H.u(ctx)) or {}).senses or {}).deaf == true then
        services.messages.add(ctx:expand_text(services.translate("Your stomach gurgles and churns.")), "bad")
        return true
    end
    return false
    end
    EOC["bio_noise_quiet_digestive_deaf"] = eoc_bio_noise_quiet_digestive_deaf

    COND["bio_noise_quiet_digestive_hearing"] = function(ctx)
        return not (((H.char_snap(H.u(ctx)) or {}).senses or {}).deaf == true)
    end

    eoc_bio_noise_quiet_digestive_hearing = function(ctx)
    if not (((H.char_snap(H.u(ctx)) or {}).senses or {}).deaf == true) then
        services.messages.add(ctx:expand_text(services.translate("Your stomach gurgles and churns loudly.")), "bad")
        return true
    end
    return false
    end
    EOC["bio_noise_quiet_digestive_hearing"] = eoc_bio_noise_quiet_digestive_hearing

    COND["bio_shakes"] = function(ctx)
        return H.char_has_bionic(H.u(ctx), "bio_shakes") and (H.char_bionic_power(H.u(ctx), "power") >= 25000000)
    end

    EOC["bio_shakes"] = function(ctx)
    if H.char_has_bionic(H.u(ctx), "bio_shakes") and (H.char_bionic_power(H.u(ctx), "power") >= 25000000) then
        services.messages.add(ctx:expand_text(services.translate("Your bionics short-circuit, causing you to tremble and shiver.")), "bad")
        services.sound.play_if_audible("elec_crackle_med", "bionics", 100)
        H.eoc_add_effect(H.u(ctx), "shakes", 300, nil, nil, nil)
        H.set_bionic_power(H.u(ctx), 25000000, "-=")
        return true
    end
    return false
    end

    COND["bio_sleepy"] = function(ctx)
        return H.char_has_bionic(H.u(ctx), "bio_sleepy") and (not (H.has_effect(H.u(ctx), "sleep")))
    end

    EOC["bio_sleepy"] = function(ctx)
    if H.char_has_bionic(H.u(ctx), "bio_sleepy") and (not (H.has_effect(H.u(ctx), "sleep"))) then
        H.set_char_val_extra(H.u(ctx), "sleepiness", 1, "+=")
        return true
    end
    return false
    end

    COND["bio_spasm"] = function(ctx)
        return H.char_has_bionic(H.u(ctx), "bio_spasm") and (not ((H.has_effect(H.u(ctx), "downed")) or (H.has_effect(H.u(ctx), "narcosis"))))
    end

    EOC["bio_spasm"] = function(ctx)
    if H.char_has_bionic(H.u(ctx), "bio_spasm") and (not ((H.has_effect(H.u(ctx), "downed")) or (H.has_effect(H.u(ctx), "narcosis")))) then
        services.messages.add(ctx:expand_text(services.translate("Your malfunctioning bionic causes you to spasm and fall to the floor!")), "bad")
        services.sound.play_if_audible("elec_crackle_high", "bionics", 100)
        local _a3 = H.u(ctx)
        if _a3 then services.characters.adjust(_a3, { pain = 1 }) end
        H.eoc_add_effect(H.u(ctx), "stunned", 1, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "downed", 1, nil, nil, true)
        return true
    end
    return false
    end

    COND["bio_trip"] = function(ctx)
        return H.char_has_bionic(H.u(ctx), "bio_trip") and (not ((H.has_effect(H.u(ctx), "visuals")) or (H.has_effect(H.u(ctx), "narcosis"))))
    end

    EOC["bio_trip"] = function(ctx)
    if H.char_has_bionic(H.u(ctx), "bio_trip") and (not ((H.has_effect(H.u(ctx), "visuals")) or (H.has_effect(H.u(ctx), "narcosis")))) then
        services.messages.add(ctx:expand_text(services.translate("Your vision pixelates!")), "bad")
        services.sound.play_if_audible("pixelated", "bionics", 100)
        H.eoc_add_effect(H.u(ctx), "visuals", 600, nil, nil, nil)
        return true
    end
    return false
    end

    EOC["black_hair"] = function(ctx)
    do local _g = H.safe_id('mutation', "natural_hair_color_black"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
    return true
    end

    EOC["blond_hair"] = function(ctx)
    do local _g = H.safe_id('mutation', "natural_hair_color_blond"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
    return true
    end

    EOC["brown_hair"] = function(ctx)
    do local _g = H.safe_id('mutation', "natural_hair_color_brown"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
    return true
    end

    COND["changing_failed"] = function(ctx)
        return (services.random.native_probability(1, (4))) == true
    end

    EOC["changing_failed"] = function(ctx)
    if services.random.native_probability(1, (4)) then
        services.messages.add(ctx:expand_text(services.translate("<CHANGING_FAILED>")), "bad")
        return true
    end
    return false
    end

    COND["changing_initiate_check"] = function(ctx)
        return (H.char_vitamin(H.u(ctx), "mutagen") >= 450) and (not (H.char_has_flag(H.u(ctx), "CHANGING")))
    end

    EOC["changing_initiate_check"] = function(ctx)
    if (H.char_vitamin(H.u(ctx), "mutagen") >= 450) and (not (H.char_has_flag(H.u(ctx), "CHANGING"))) then
        do
            local _ids, _wts = {}, {}
            table.insert(_ids, "changing_failed"); table.insert(_wts, math.max(0, 2500))
            table.insert(_ids, "changing_successful"); table.insert(_wts, math.max(0, H.char_vitamin(H.u(ctx), "mutagen")))
            local _wi = services.random.weighted_index(_wts)
            if _wi and _ids[_wi] then H.run_eoc(_ids[_wi], ctx) end
        end
        return true
    end
    return false
    end

    COND["changing_reqs_not_met"] = function(ctx)
        return (services.random.native_probability(1, (3))) == true
    end

    eoc_changing_reqs_not_met = function(ctx)
    if services.random.native_probability(1, (3)) then
        services.messages.add(ctx:expand_text(services.translate("<CHANGING_ENDS>")), "bad")
        H.lose_trait(H.u(ctx), "CHANGING")
        do local _a, _v = H.u(ctx), "mutagen"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        return true
    end
    return false
    end
    EOC["changing_reqs_not_met"] = eoc_changing_reqs_not_met

    EOC["changing_successful"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("<CHANGING_SUCCESS>")), "mixed")
    do local _g = H.safe_id('mutation', "CHANGING"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
    if H.u(ctx) then services.mutations.mutate(H.u(ctx), 0, true) end
    return true
    end

    COND["chitin2_molt_timer1"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "CHITIN2") == 1) and (not (H.has_effect(H.u(ctx), "molting"))) and (not (H.has_effect(H.u(ctx), "molting_imminent"))) and (not (H.char_has_trait(H.u(ctx), "CHITIN3") == 1)) and (not (H.char_has_trait(H.u(ctx), "CRUSTACEAN_CARAPACE") == 1))
    end

    EOC["chitin2_molt_timer1"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "CHITIN2") == 1) and (not (H.has_effect(H.u(ctx), "molting"))) and (not (H.has_effect(H.u(ctx), "molting_imminent"))) and (not (H.char_has_trait(H.u(ctx), "CHITIN3") == 1)) and (not (H.char_has_trait(H.u(ctx), "CRUSTACEAN_CARAPACE") == 1)) then
        H.eoc_add_effect(H.u(ctx), "molting", -1, nil, 1, nil)
        return true
    end
    return false
    end

    COND["chitin2_molt_timer2"] = function(ctx)
        return (H.has_effect(H.u(ctx), "molting")) and (not (H.has_effect(H.u(ctx), "molting_imminent"))) and (not (H.char_has_trait(H.u(ctx), "CHITIN3") == 1)) and (not (H.char_has_trait(H.u(ctx), "CRUSTACEAN_CARAPACE") == 1))
    end

    EOC["chitin2_molt_timer2"] = function(ctx)
    if (H.has_effect(H.u(ctx), "molting")) and (not (H.has_effect(H.u(ctx), "molting_imminent"))) and (not (H.char_has_trait(H.u(ctx), "CHITIN3") == 1)) and (not (H.char_has_trait(H.u(ctx), "CRUSTACEAN_CARAPACE") == 1)) then
        H.eoc_add_effect(H.u(ctx), "molting_imminent", -1, nil, 1, nil)
        do local _eg = H.safe_id('effect', "molting"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    COND["chitin2_molt_timer4"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "CHITIN2_MOLTED") == 1) and (not (H.has_effect(H.u(ctx), "molting"))) and (not (H.has_effect(H.u(ctx), "molting_imminent"))) and (not (H.char_has_trait(H.u(ctx), "CHITIN3_MOLTED") == 1)) and (not (H.char_has_trait(H.u(ctx), "CRUSTACEAN_CARAPACE_MOLTED") == 1))
    end

    EOC["chitin2_molt_timer4"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "CHITIN2_MOLTED") == 1) and (not (H.has_effect(H.u(ctx), "molting"))) and (not (H.has_effect(H.u(ctx), "molting_imminent"))) and (not (H.char_has_trait(H.u(ctx), "CHITIN3_MOLTED") == 1)) and (not (H.char_has_trait(H.u(ctx), "CRUSTACEAN_CARAPACE_MOLTED") == 1)) then
        services.messages.add(ctx:expand_text(services.translate("Your exoskeleton has finished hardening.")), "good")
        H.lose_trait(H.u(ctx), "CHITIN_MOLTED")
        H.lose_trait(H.u(ctx), "CHITIN2_MOLTED")
        do local _g = H.safe_id('mutation', "CHITIN"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        do local _g = H.safe_id('mutation', "CHITIN2"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        return true
    end
    return false
    end

    COND["chitin2_molt_timer_3"] = function(ctx)
        return (H.has_effect(H.u(ctx), "molting_imminent")) and (not (H.has_effect(H.u(ctx), "molting"))) and (not (H.char_has_trait(H.u(ctx), "CHITIN3") == 1)) and (not (H.char_has_trait(H.u(ctx), "CRUSTACEAN_CARAPACE") == 1))
    end

    EOC["chitin2_molt_timer_3"] = function(ctx)
    if (H.has_effect(H.u(ctx), "molting_imminent")) and (not (H.has_effect(H.u(ctx), "molting"))) and (not (H.char_has_trait(H.u(ctx), "CHITIN3") == 1)) and (not (H.char_has_trait(H.u(ctx), "CRUSTACEAN_CARAPACE") == 1)) then
        H.eoc_add_effect(H.u(ctx), "narcosis", 300, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "sleep", 300, nil, nil, nil)
        services.messages.add(ctx:expand_text(services.translate("Your exoskeleton grows steadily more rigid until you can no longer move.  You strain against it for a few minutes, and it peels and cracks away in chunks like a plaster mold, revealing a soft and tender new layer beneath.")), "bad")
        H.lose_trait(H.u(ctx), "CHITIN2")
        H.lose_trait(H.u(ctx), "CHITIN")
        do local _eg = H.safe_id('effect', "molting_imminent"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.eoc_spawn_item(H.u(ctx), "chitin_piece", 3, false, false, nil)
        do local _g = H.safe_id('mutation', "CHITIN_MOLTED"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        do local _g = H.safe_id('mutation', "CHITIN2_MOLTED"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        return true
    end
    return false
    end

    COND["chitin3_molt_timer1"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "CHITIN2") == 1) and ((H.char_has_trait(H.u(ctx), "CHITIN3") == 1) or (H.char_has_trait(H.u(ctx), "CRUSTACEAN_CARAPACE") == 1)) and (not (H.has_effect(H.u(ctx), "molting"))) and (not (H.has_effect(H.u(ctx), "molting_imminent")))
    end

    EOC["chitin3_molt_timer1"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "CHITIN2") == 1) and ((H.char_has_trait(H.u(ctx), "CHITIN3") == 1) or (H.char_has_trait(H.u(ctx), "CRUSTACEAN_CARAPACE") == 1)) and (not (H.has_effect(H.u(ctx), "molting"))) and (not (H.has_effect(H.u(ctx), "molting_imminent"))) then
        H.eoc_add_effect(H.u(ctx), "molting", -1, nil, 1, nil)
        return true
    end
    return false
    end

    COND["chitin3_molt_timer2"] = function(ctx)
        return (H.has_effect(H.u(ctx), "molting")) and (H.char_has_trait(H.u(ctx), "CHITIN2") == 1) and ((H.char_has_trait(H.u(ctx), "CHITIN3") == 1) or (H.char_has_trait(H.u(ctx), "CRUSTACEAN_CARAPACE") == 1)) and (not (H.has_effect(H.u(ctx), "molting_imminent")))
    end

    EOC["chitin3_molt_timer2"] = function(ctx)
    if (H.has_effect(H.u(ctx), "molting")) and (H.char_has_trait(H.u(ctx), "CHITIN2") == 1) and ((H.char_has_trait(H.u(ctx), "CHITIN3") == 1) or (H.char_has_trait(H.u(ctx), "CRUSTACEAN_CARAPACE") == 1)) and (not (H.has_effect(H.u(ctx), "molting_imminent"))) then
        H.eoc_add_effect(H.u(ctx), "molting_imminent", -1, nil, 1, nil)
        do local _eg = H.safe_id('effect', "molting"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    COND["chitin3_molt_timer3"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "CHITIN2") == 1) and (H.char_has_trait(H.u(ctx), "CHITIN3") == 1) and (H.has_effect(H.u(ctx), "molting_imminent")) and (not (H.has_effect(H.u(ctx), "molting")))
    end

    EOC["chitin3_molt_timer3"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "CHITIN2") == 1) and (H.char_has_trait(H.u(ctx), "CHITIN3") == 1) and (H.has_effect(H.u(ctx), "molting_imminent")) and (not (H.has_effect(H.u(ctx), "molting"))) then
        H.eoc_add_effect(H.u(ctx), "narcosis", 900, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "sleep", 900, nil, nil, nil)
        services.messages.add(ctx:expand_text(services.translate("Your exoskeleton locks up around you like a straitjacket, completely immobilizing you.  As you try to move, you begin to feel it painlessly rip, opening a hole through which you can slowly emerge, raw, soft, and vulnerable.")), "bad")
        H.lose_trait(H.u(ctx), "CHITIN3")
        H.lose_trait(H.u(ctx), "CHITIN2")
        H.lose_trait(H.u(ctx), "CHITIN")
        do local _eg = H.safe_id('effect', "molting_imminent"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.eoc_spawn_item(H.u(ctx), "chitin_piece", 4, false, false, nil)
        do local _g = H.safe_id('mutation', "CHITIN_MOLTED"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        do local _g = H.safe_id('mutation', "CHITIN2_MOLTED"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        do local _g = H.safe_id('mutation', "CHITIN3_MOLTED"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        return true
    end
    return false
    end

    COND["chitin3_molt_timer4"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "CHITIN2_MOLTED") == 1) and (H.char_has_trait(H.u(ctx), "CHITIN3_MOLTED") == 1) and (not (H.has_effect(H.u(ctx), "molting"))) and (not (H.has_effect(H.u(ctx), "molting_imminent")))
    end

    EOC["chitin3_molt_timer4"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "CHITIN2_MOLTED") == 1) and (H.char_has_trait(H.u(ctx), "CHITIN3_MOLTED") == 1) and (not (H.has_effect(H.u(ctx), "molting"))) and (not (H.has_effect(H.u(ctx), "molting_imminent"))) then
        services.messages.add(ctx:expand_text(services.translate("Your exoskeleton has finished hardening.")), "good")
        H.lose_trait(H.u(ctx), "CHITIN3_MOLTED")
        H.lose_trait(H.u(ctx), "CHITIN2_MOLTED")
        H.lose_trait(H.u(ctx), "CHITIN_MOLTED")
        do local _g = H.safe_id('mutation', "CHITIN"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        do local _g = H.safe_id('mutation', "CHITIN2"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        do local _g = H.safe_id('mutation', "CHITIN3"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        return true
    end
    return false
    end

    COND["chitin_carapace_molt_timer3"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "CHITIN2") == 1) and (H.char_has_trait(H.u(ctx), "CRUSTACEAN_CARAPACE") == 1) and (H.has_effect(H.u(ctx), "molting_imminent")) and (not (H.has_effect(H.u(ctx), "molting")))
    end

    EOC["chitin_carapace_molt_timer3"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "CHITIN2") == 1) and (H.char_has_trait(H.u(ctx), "CRUSTACEAN_CARAPACE") == 1) and (H.has_effect(H.u(ctx), "molting_imminent")) and (not (H.has_effect(H.u(ctx), "molting"))) then
        H.eoc_add_effect(H.u(ctx), "narcosis", 900, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "sleep", 900, nil, nil, nil)
        services.messages.add(ctx:expand_text(services.translate("Your exoskeleton locks up around you like a straitjacket, completely immobilizing you.  As you try to move, you begin to feel it painlessly rip, opening a hole through which you can slowly emerge, raw, soft, and vulnerable.")), "bad")
        H.lose_trait(H.u(ctx), "CRUSTACEAN_CARAPACE")
        H.lose_trait(H.u(ctx), "CHITIN2")
        H.lose_trait(H.u(ctx), "CHITIN")
        do local _eg = H.safe_id('effect', "molting_imminent"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.eoc_spawn_item(H.u(ctx), "chitin_piece", 5, false, false, nil)
        do local _g = H.safe_id('mutation', "CHITIN_MOLTED"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        do local _g = H.safe_id('mutation', "CHITIN2_MOLTED"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        do local _g = H.safe_id('mutation', "CRUSTACEAN_CARAPACE_MOLTED"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        return true
    end
    return false
    end

    COND["chitin_carapace_molt_timer4"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "CHITIN2_MOLTED") == 1) and (H.char_has_trait(H.u(ctx), "CRUSTACEAN_CARAPACE_MOLTED") == 1) and (not (H.has_effect(H.u(ctx), "molting"))) and (not (H.has_effect(H.u(ctx), "molting_imminent")))
    end

    EOC["chitin_carapace_molt_timer4"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "CHITIN2_MOLTED") == 1) and (H.char_has_trait(H.u(ctx), "CRUSTACEAN_CARAPACE_MOLTED") == 1) and (not (H.has_effect(H.u(ctx), "molting"))) and (not (H.has_effect(H.u(ctx), "molting_imminent"))) then
        services.messages.add(ctx:expand_text(services.translate("Your exoskeleton has finished hardening.")), "good")
        H.lose_trait(H.u(ctx), "CRUSTACEAN_CARAPACE_MOLTED")
        H.lose_trait(H.u(ctx), "CHITIN2_MOLTED")
        H.lose_trait(H.u(ctx), "CHITIN_MOLTED")
        do local _g = H.safe_id('mutation', "CHITIN"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        do local _g = H.safe_id('mutation', "CHITIN2"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        do local _g = H.safe_id('mutation', "CRUSTACEAN_CARAPACE"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        return true
    end
    return false
    end

    COND["eoc_quadraphract_deltas"] = function(ctx)
        return (H.time_since(H.var_num_opt(H.u(ctx), "timer_quadraphract_deltas"), 1) > 60) and (H.mons_nearby(H.u(ctx), { "mon_yrax_delta" }, 40, nil) < 3)
    end

    eoc_quadraphract_deltas = function(ctx)
    if (H.time_since(H.var_num_opt(H.u(ctx), "timer_quadraphract_deltas"), 1) > 60) and (H.mons_nearby(H.u(ctx), { "mon_yrax_delta" }, 40, nil) < 3) then
        H.set_var("actor", H.u(ctx), ctx, "timer_quadraphract_deltas", services.turn())
        do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_yrax_delta") or H.safe_id('monster_group', "mon_yrax_delta"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = 5, min_radius = 1, max_radius = 2 }); 
            if _sr.ok and _sr.value and (_sr.value.spawned or 0) > 0 then services.messages.add(ctx:expand_text(services.translate("Shards of gleaming alloy detach from the quadraphract's surface!")), 'warning') end
        end end
        return true
    end
    return false
    end
    EOC["eoc_quadraphract_deltas"] = eoc_quadraphract_deltas

    EOC["eoc_quadraphract_walker"] = function(ctx)
    H.set_var("context", nil, ctx, "quad_uid", H.var_num(H.u(ctx), "quad_uid"))
    H.eoc_loc_var(H.u(ctx), ctx, "context", "quad_pos_1", nil, nil, nil, nil, { dx = 1 }, false, true, {  }, {  })
    H.eoc_loc_var(H.u(ctx), ctx, "context", "quad_pos_2", nil, nil, nil, nil, { dx = -1 }, false, true, {  }, {  })
    H.eoc_loc_var(H.u(ctx), ctx, "context", "quad_pos_3", nil, nil, nil, nil, { dy = 1 }, false, true, {  }, {  })
    H.eoc_loc_var(H.u(ctx), ctx, "context", "quad_pos_4", nil, nil, nil, nil, { dy = -1 }, false, true, {  }, {  })
    do local _cs = H.creature_snap(H.u(ctx)); if _cs then local _mr = services.monsters.nearby(_cs.position, 20, { H.safe_id('monster', "mon_yrax_quadraphract_leg") }); for _, _m in ipairs((_mr.ok and _mr.value) or {}) do for _, _eid in ipairs({ "quadraphract_leg_tp" }) do H.run_eoc(_eid, ctx, nil, _m, ctx.u) end end end end
    return true
    end

    COND["eoc_update_quadraphract_walkers"] = function(ctx)
        return H.mons_nearby(H.u(ctx), { "mon_yrax_quadraphract" }, 60, nil) >= 1
    end

    eoc_update_quadraphract_walkers = function(ctx)
    if H.mons_nearby(H.u(ctx), { "mon_yrax_quadraphract" }, 60, nil) >= 1 then
        H.set_var("global", nil, ctx, "updating_quadraphracts", 1)
        do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:eoc_update_quadraphract_walkers", nil) end end
        do local _cs = H.creature_snap(H.u(ctx)); if _cs then local _mr = services.monsters.nearby(_cs.position, 65, { H.safe_id('monster', "mon_yrax_quadraphract") }); for _, _m in ipairs((_mr.ok and _mr.value) or {}) do for _, _eid in ipairs({ "eoc_quadraphract_walker" }) do H.run_eoc(_eid, ctx, nil, _m, ctx.u) end end end end
        return true
    else
        H.set_var("global", nil, ctx, "updating_quadraphracts", 0)
        return false
    end
    end
    EOC["eoc_update_quadraphract_walkers"] = eoc_update_quadraphract_walkers

    EOC["gray_hair"] = function(ctx)
    do local _g = H.safe_id('mutation', "natural_hair_color_gray"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
    return true
    end

    COND["mut_eyestalk"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "EYESTALKS1") == 1) and (not ((H.has_effect(H.u(ctx), "visuals")) or (H.has_effect(H.u(ctx), "narcosis"))))
    end

    EOC["mut_eyestalk"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "EYESTALKS1") == 1) and (not ((H.has_effect(H.u(ctx), "visuals")) or (H.has_effect(H.u(ctx), "narcosis")))) then
        services.messages.add(ctx:expand_text(services.translate("Your vision inverts!")), "bad")
        services.sound.play_if_audible("pixelated", "bionics", 50)
        H.eoc_add_effect(H.u(ctx), "visuals", 600, nil, nil, nil)
        return true
    end
    return false
    end

    EOC["quadraphract_leg_assign"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "quad_id", (ctx:get_number("quad_uid") or 0))
    return true
    end

    COND["quadraphract_leg_dies"] = function(ctx)
        return H.var_num(H.u(ctx), "quad_id") == (ctx:get_number("uid") or 0)
    end

    EOC["quadraphract_leg_dies"] = function(ctx)
    if H.var_num(H.u(ctx), "quad_id") == (ctx:get_number("uid") or 0) then
        H.eoc_cast_spell(H.u(ctx), "quadraphract_hurt_self", false, nil)
        return true
    end
    return false
    end

    COND["quadraphract_leg_hurt"] = function(ctx)
        return H.var_num(H.u(ctx), "quad_uid") == (ctx:get_number("uid") or 0)
    end

    EOC["quadraphract_leg_hurt"] = function(ctx)
    if H.var_num(H.u(ctx), "quad_uid") == (ctx:get_number("uid") or 0) then
        H.eoc_cast_spell(H.u(ctx), "quadraphract_hurt_self", false, nil)
        return true
    end
    return false
    end

    COND["quadraphract_leg_tp"] = function(ctx)
        return H.var_num(H.u(ctx), "quad_id") == (ctx:get_number("quad_uid") or 0)
    end

    EOC["quadraphract_leg_tp"] = function(ctx)
    if H.var_num(H.u(ctx), "quad_id") == (ctx:get_number("quad_uid") or 0) then
        H.teleport_to_var(ctx, "context", nil, "quad_pos_1")
        H.teleport_to_var(ctx, "context", nil, "quad_pos_2")
        H.teleport_to_var(ctx, "context", nil, "quad_pos_3")
        H.teleport_to_var(ctx, "context", nil, "quad_pos_4")
        return true
    end
    return false
    end

    EOC["red_hair"] = function(ctx)
    do local _g = H.safe_id('mutation', "natural_hair_color_red"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
    return true
    end

    eoc_refund_power = function(ctx)
    H.set_bionic_power(H.u(ctx), (ctx:get_number("act_cost") or 0), "+=")
    return true
    end
    EOC["refund_power"] = eoc_refund_power

    COND["regrow_timer_lupine"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "LUPINE_FUR_SUMMER") == 1) and (not (services.time_snapshot().season_id == string.lower("summer")))
    end

    EOC["regrow_timer_lupine"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "LUPINE_FUR_SUMMER") == 1) and (not (services.time_snapshot().season_id == string.lower("summer"))) then
        services.messages.add(ctx:expand_text(services.translate("It looks like your coat has grown back in for the colder seasons.")), "good")
        H.lose_trait(H.u(ctx), "LUPINE_FUR_SUMMER")
        do local _g = H.safe_id('mutation', "LUPINE_FUR"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        return true
    end
    return false
    end

    COND["regrow_timer_ursine"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "URSINE_FUR_SUMMER") == 1) and (not (services.time_snapshot().season_id == string.lower("summer")))
    end

    EOC["regrow_timer_ursine"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "URSINE_FUR_SUMMER") == 1) and (not (services.time_snapshot().season_id == string.lower("summer"))) then
        services.messages.add(ctx:expand_text(services.translate("It looks like your coat has grown back in for the colder seasons.")), "good")
        H.lose_trait(H.u(ctx), "URSINE_FUR_SUMMER")
        do local _g = H.safe_id('mutation', "URSINE_FUR"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        return true
    end
    return false
    end

    EOC["reset_all_artificial_hair_types"] = function(ctx)
    H.lose_trait(H.u(ctx), "artificial_hair_buzzcut")
    H.lose_trait(H.u(ctx), "artificial_hair_crewcut")
    H.lose_trait(H.u(ctx), "artificial_hair_short")
    H.lose_trait(H.u(ctx), "artificial_hair_short_no_fringe")
    H.lose_trait(H.u(ctx), "artificial_hair_short_over_eye")
    H.lose_trait(H.u(ctx), "artificial_hair_medium")
    H.lose_trait(H.u(ctx), "artificial_hair_mohawk")
    H.lose_trait(H.u(ctx), "artificial_hair_long")
    H.lose_trait(H.u(ctx), "artificial_hair_long_mohawk")
    H.lose_trait(H.u(ctx), "artificial_hair_mullet")
    H.lose_trait(H.u(ctx), "artificial_hair_long_over_eye")
    H.lose_trait(H.u(ctx), "artificial_hair_messy")
    H.lose_trait(H.u(ctx), "artificial_hair_very_long")
    H.lose_trait(H.u(ctx), "artificial_hair_extremely_long")
    H.lose_trait(H.u(ctx), "artificial_hair_body_length")
    H.lose_trait(H.u(ctx), "artificial_hair_modern")
    H.lose_trait(H.u(ctx), "artificial_hair_puff")
    H.lose_trait(H.u(ctx), "artificial_hair_beaded")
    H.lose_trait(H.u(ctx), "artificial_hair_curls")
    H.lose_trait(H.u(ctx), "artificial_hair_bun")
    H.lose_trait(H.u(ctx), "artificial_hair_punk_long")
    H.lose_trait(H.u(ctx), "artificial_hair_braid")
    H.lose_trait(H.u(ctx), "artificial_hair_detective")
    H.lose_trait(H.u(ctx), "artificial_hair_super_princess")
    H.lose_trait(H.u(ctx), "artificial_hair_twintails")
    H.lose_trait(H.u(ctx), "artificial_hair_bald")
    H.lose_trait(H.u(ctx), "artificial_hair_fro")
    H.lose_trait(H.u(ctx), "artificial_hair_ponytail")
    return true
    end

    EOC["reset_all_beard_types"] = function(ctx)
    H.lose_trait(H.u(ctx), "FACIAL_HAIR_NECKBEARD")
    H.lose_trait(H.u(ctx), "FACIAL_HAIR_SIDEBURNS")
    H.lose_trait(H.u(ctx), "FACIAL_HAIR_SOUL_PATCH")
    H.lose_trait(H.u(ctx), "FACIAL_HAIR_CHIN_STRIP")
    H.lose_trait(H.u(ctx), "FACIAL_HAIR_3DAYSTUBBLE")
    H.lose_trait(H.u(ctx), "FACIAL_HAIR_TOOTHBRUSH")
    H.lose_trait(H.u(ctx), "FACIAL_HAIR_CHIN_STRAP")
    H.lose_trait(H.u(ctx), "FACIAL_HAIR_MUSTACHE")
    H.lose_trait(H.u(ctx), "FACIAL_HAIR_NECKBEARD")
    H.lose_trait(H.u(ctx), "FACIAL_HAIR_WALRUS")
    H.lose_trait(H.u(ctx), "FACIAL_HAIR_ZAPPA")
    H.lose_trait(H.u(ctx), "FACIAL_HAIR_GOATEE")
    H.lose_trait(H.u(ctx), "FACIAL_HAIR_CIRCLE")
    H.lose_trait(H.u(ctx), "FACIAL_HAIR_SHORTBOXED")
    H.lose_trait(H.u(ctx), "FACIAL_HAIR_HORSESHOE")
    H.lose_trait(H.u(ctx), "FACIAL_HAIR_MUTTONCHOPS")
    H.lose_trait(H.u(ctx), "FACIAL_HAIR_GUNSLINGER")
    H.lose_trait(H.u(ctx), "FACIAL_HAIR_CHIN_CURTAIN")
    H.lose_trait(H.u(ctx), "FACIAL_HAIR_HANDLEBAR")
    H.lose_trait(H.u(ctx), "FACIAL_HAIR_VANDYKE")
    H.lose_trait(H.u(ctx), "FACIAL_HAIR_BEARD")
    H.lose_trait(H.u(ctx), "FACIAL_HAIR_ANCHOR")
    H.lose_trait(H.u(ctx), "FACIAL_HAIR_ROYALE")
    H.lose_trait(H.u(ctx), "FACIAL_HAIR_SHENANDOAH")
    H.lose_trait(H.u(ctx), "FACIAL_HAIR_BEARD_LONG")
    H.lose_trait(H.u(ctx), "FACIAL_HAIR_BEARD_VERY_LONG")
    return true
    end

    EOC["reset_all_hair_types"] = function(ctx)
    H.lose_trait(H.u(ctx), "hair_buzzcut")
    H.lose_trait(H.u(ctx), "hair_crewcut")
    H.lose_trait(H.u(ctx), "hair_short")
    H.lose_trait(H.u(ctx), "hair_short_no_fringe")
    H.lose_trait(H.u(ctx), "hair_short_over_eye")
    H.lose_trait(H.u(ctx), "hair_medium")
    H.lose_trait(H.u(ctx), "hair_mohawk")
    H.lose_trait(H.u(ctx), "hair_long")
    H.lose_trait(H.u(ctx), "hair_long_mohawk")
    H.lose_trait(H.u(ctx), "hair_mullet")
    H.lose_trait(H.u(ctx), "hair_long_over_eye")
    H.lose_trait(H.u(ctx), "hair_messy")
    H.lose_trait(H.u(ctx), "hair_very_long")
    H.lose_trait(H.u(ctx), "hair_extremely_long")
    H.lose_trait(H.u(ctx), "hair_body_length")
    H.lose_trait(H.u(ctx), "hair_modern")
    H.lose_trait(H.u(ctx), "hair_puff")
    H.lose_trait(H.u(ctx), "hair_beaded")
    H.lose_trait(H.u(ctx), "hair_curls")
    H.lose_trait(H.u(ctx), "hair_bun")
    H.lose_trait(H.u(ctx), "hair_punk_long")
    H.lose_trait(H.u(ctx), "hair_braid")
    H.lose_trait(H.u(ctx), "hair_detective")
    H.lose_trait(H.u(ctx), "hair_super_princess")
    H.lose_trait(H.u(ctx), "hair_twintails")
    H.lose_trait(H.u(ctx), "hair_bald")
    H.lose_trait(H.u(ctx), "hair_fro")
    H.lose_trait(H.u(ctx), "hair_ponytail")
    return true
    end

    COND["shed_summer_timer_lupine"] = function(ctx)
        return (services.time_snapshot().season_id == string.lower("summer")) and (H.char_has_trait(H.u(ctx), "LUPINE_FUR") == 1)
    end

    EOC["shed_summer_timer_lupine"] = function(ctx)
    if (services.time_snapshot().season_id == string.lower("summer")) and (H.char_has_trait(H.u(ctx), "LUPINE_FUR") == 1) then
        services.messages.add(ctx:expand_text(services.translate("You've been shedding for a while, and your coat feels noticeably lighter.")), "good")
        H.lose_trait(H.u(ctx), "LUPINE_FUR")
        do local _g = H.safe_id('mutation', "LUPINE_FUR_SUMMER"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        return true
    end
    return false
    end

    COND["shed_summer_timer_ursine"] = function(ctx)
        return (services.time_snapshot().season_id == string.lower("summer")) and (H.char_has_trait(H.u(ctx), "URSINE_FUR") == 1)
    end

    EOC["shed_summer_timer_ursine"] = function(ctx)
    if (services.time_snapshot().season_id == string.lower("summer")) and (H.char_has_trait(H.u(ctx), "URSINE_FUR") == 1) then
        services.messages.add(ctx:expand_text(services.translate("You've been shedding for a while, and your coat feels noticeably lighter.")), "good")
        H.lose_trait(H.u(ctx), "URSINE_FUR")
        do local _g = H.safe_id('mutation', "URSINE_FUR_SUMMER"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        return true
    end
    return false
    end

    EOC["white_hair"] = function(ctx)
    do local _g = H.safe_id('mutation', "natural_hair_color_white"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
    return true
    end

    EOC["EOC_BIONIC_WEARMAN_SELECTOR"] = function(ctx)
    do
        local _choices, _targets = {}, {}
        do local _en = (E.cond["EOC_BIONIC_WEARMAN_ACTIVATE_MUSIC"] == nil or E.cond["EOC_BIONIC_WEARMAN_ACTIVATE_MUSIC"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Music")), description = ctx:expand_text(services.translate("Activate the WearMan in music mode.")), enabled = _en, hotkey = nil }); _targets[tostring(1)] = "EOC_BIONIC_WEARMAN_ACTIVATE_MUSIC" end end
        do local _en = (E.cond["EOC_BIONIC_WEARMAN_ACTIVATE_RADIO"] == nil or E.cond["EOC_BIONIC_WEARMAN_ACTIVATE_RADIO"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Radio")), description = ctx:expand_text(services.translate("Activate the WearMan in radio mode.")), enabled = _en, hotkey = nil }); _targets[tostring(2)] = "EOC_BIONIC_WEARMAN_ACTIVATE_RADIO" end end
        if #_choices > 0 then
            local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Pick the action")), allow_cancel = true })
            if _res and _res.accepted and _res.id and _targets[_res.id] then
                H.run_eoc(_targets[_res.id], ctx)
            end
        end
    end
    return true
    end

    COND["EOC_GENERIC_SPELL_MUTATION"] = function(ctx)
        return ((H.var_exists('context', nil, ctx, "prep_time") and H.var_exists('context', nil, ctx, "spell_to_cast") and H.var_exists('context', nil, ctx, "message_success") and H.var_exists('context', nil, ctx, "message_fail")) and ((((H.char_snap(H.u(ctx)) or {}).needs or {}).stamina or 0) > (ctx:get_number("energy_amount") or 0))) == true
    end

    eoc_generic_spell_mutation = function(ctx)
    if (H.var_exists('context', nil, ctx, "prep_time") and H.var_exists('context', nil, ctx, "spell_to_cast") and H.var_exists('context', nil, ctx, "message_success") and H.var_exists('context', nil, ctx, "message_fail")) and ((((H.char_snap(H.u(ctx)) or {}).needs or {}).stamina or 0) > (ctx:get_number("energy_amount") or 0)) then
        local _u10 = H.u(ctx)
        if _u10 then services.characters.adjust(_u10, { moves = -math.floor((ctx:get_number("prep_time") or 0) * 100) }) end
        H.set_char_val_extra(H.u(ctx), "stamina", (ctx:get_number("energy_amount") or 0), "-=")
        eoc_generic_spell_mutation_act(H.sub_ctx(ctx))
        return true
    else
        services.messages.add(H.var_str("context", nil, ctx, "message_fail", ""), "bad")
        return false
    end
    end
    EOC["EOC_GENERIC_SPELL_MUTATION"] = eoc_generic_spell_mutation

    COND["EOC_MUTE_BEAK_LOSE_1"] = function(ctx)
        return ("BEAK" == (H.var_str("context", nil, ctx, "trait", "")))
    end

    EOC["EOC_MUTE_BEAK_LOSE_1"] = function(ctx)
    if "BEAK" == (H.var_str("context", nil, ctx, "trait", "")) then
        do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_MUTE_BEAK_LOSE_2", nil) end end
        return true
    end
    return false
    end

    COND["EOC_MUTE_GASTROPOD_LOSE_1"] = function(ctx)
        return ("GASTROPOD_EXTREMITY2" == (H.var_str("context", nil, ctx, "trait", ""))) or ("GASTROPOD_EXTREMITY3" == (H.var_str("context", nil, ctx, "trait", "")))
    end

    EOC["EOC_MUTE_GASTROPOD_LOSE_1"] = function(ctx)
    if ("GASTROPOD_EXTREMITY2" == (H.var_str("context", nil, ctx, "trait", ""))) or ("GASTROPOD_EXTREMITY3" == (H.var_str("context", nil, ctx, "trait", ""))) then
        do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_MUTE_GASTROPOD_LOSE_2", nil) end end
        return true
    end
    return false
    end

    EOC["EOC_bio_hydraulics"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("Your muscles hiss as hydraulic strength fills them!")), "good")
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then services.sound.emit(_p, 19, "activity", ctx:expand_text(services.translate("HISISSS!")), false) end end
    do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_bio_hydraulics_act", nil) end end
    return true
    end

    COND["black_hair_dye"] = function(ctx)
        return H.char_has_item(H.u(ctx), "hair_dye_black")
    end

    EOC["black_hair_dye"] = function(ctx)
    if H.char_has_item(H.u(ctx), "hair_dye_black") then
        services.messages.add(ctx:expand_text(services.translate("You finish dyeing your hair.")), "neutral")
        eoc_apply_hair_dye(H.sub_ctx(ctx, { ["color_id"] = "black" }))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You don't have any black hair dye!")), "neutral")
        return false
    end
    end

    COND["blond_hair_dye"] = function(ctx)
        return H.char_has_item(H.u(ctx), "hair_dye_blond")
    end

    EOC["blond_hair_dye"] = function(ctx)
    if H.char_has_item(H.u(ctx), "hair_dye_blond") then
        services.messages.add(ctx:expand_text(services.translate("You finish dyeing your hair.")), "neutral")
        eoc_apply_hair_dye(H.sub_ctx(ctx, { ["color_id"] = "blond" }))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You don't have any blond hair dye!")), "neutral")
        return false
    end
    end

    COND["blue_hair_dye"] = function(ctx)
        return H.char_has_item(H.u(ctx), "hair_dye_blue")
    end

    EOC["blue_hair_dye"] = function(ctx)
    if H.char_has_item(H.u(ctx), "hair_dye_blue") then
        services.messages.add(ctx:expand_text(services.translate("You finish dyeing your hair.")), "neutral")
        eoc_apply_hair_dye(H.sub_ctx(ctx, { ["color_id"] = "blue" }))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You don't have any blue hair dye!")), "neutral")
        return false
    end
    end

    COND["brown_hair_dye"] = function(ctx)
        return H.char_has_item(H.u(ctx), "hair_dye_brown")
    end

    EOC["brown_hair_dye"] = function(ctx)
    if H.char_has_item(H.u(ctx), "hair_dye_brown") then
        services.messages.add(ctx:expand_text(services.translate("You finish dyeing your hair.")), "neutral")
        eoc_apply_hair_dye(H.sub_ctx(ctx, { ["color_id"] = "brown" }))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You don't have any brown hair dye!")), "neutral")
        return false
    end
    end

    COND["gray_hair_dye"] = function(ctx)
        return H.char_has_item(H.u(ctx), "hair_dye_gray")
    end

    EOC["gray_hair_dye"] = function(ctx)
    if H.char_has_item(H.u(ctx), "hair_dye_gray") then
        services.messages.add(ctx:expand_text(services.translate("You finish dyeing your hair.")), "neutral")
        eoc_apply_hair_dye(H.sub_ctx(ctx, { ["color_id"] = "gray" }))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You don't have any gray hair dye!")), "neutral")
        return false
    end
    end

    COND["green_hair_dye"] = function(ctx)
        return H.char_has_item(H.u(ctx), "hair_dye_green")
    end

    EOC["green_hair_dye"] = function(ctx)
    if H.char_has_item(H.u(ctx), "hair_dye_green") then
        services.messages.add(ctx:expand_text(services.translate("You finish dyeing your hair.")), "neutral")
        eoc_apply_hair_dye(H.sub_ctx(ctx, { ["color_id"] = "green" }))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You don't have any green hair dye!")), "neutral")
        return false
    end
    end

    COND["pink_hair_dye"] = function(ctx)
        return H.char_has_item(H.u(ctx), "hair_dye_pink")
    end

    EOC["pink_hair_dye"] = function(ctx)
    if H.char_has_item(H.u(ctx), "hair_dye_pink") then
        services.messages.add(ctx:expand_text(services.translate("You finish dyeing your hair.")), "neutral")
        eoc_apply_hair_dye(H.sub_ctx(ctx, { ["color_id"] = "pink" }))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You don't have any pink hair dye!")), "neutral")
        return false
    end
    end

    COND["red_hair_dye"] = function(ctx)
        return H.char_has_item(H.u(ctx), "hair_dye_red")
    end

    EOC["red_hair_dye"] = function(ctx)
    if H.char_has_item(H.u(ctx), "hair_dye_red") then
        services.messages.add(ctx:expand_text(services.translate("You finish dyeing your hair.")), "neutral")
        eoc_apply_hair_dye(H.sub_ctx(ctx, { ["color_id"] = "red" }))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You don't have any red hair dye!")), "neutral")
        return false
    end
    end

    COND["white_hair_dye"] = function(ctx)
        return H.char_has_item(H.u(ctx), "hair_dye_white")
    end

    EOC["white_hair_dye"] = function(ctx)
    if H.char_has_item(H.u(ctx), "hair_dye_white") then
        services.messages.add(ctx:expand_text(services.translate("You finish dyeing your hair.")), "neutral")
        eoc_apply_hair_dye(H.sub_ctx(ctx, { ["color_id"] = "white" }))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You don't have any white hair dye!")), "neutral")
        return false
    end
    end

    COND["reset_natural_hair_color"] = function(ctx)
        return (H.var_exists('context', nil, ctx, "trait_id")) == true
    end

    eoc_reset_natural_hair_color = function(ctx)
    if H.var_exists('context', nil, ctx, "trait_id") then
        eoc_assign_random_natural_hair_color(H.sub_ctx(ctx))
        if H.char_has_trait(H.u(ctx), "natural_hair_color_black") == 1 then
            do local _g = H.safe_id('mutation', H.var_str("context", nil, ctx, "trait_id", "")); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, "black") end end
        else
            if H.char_has_trait(H.u(ctx), "natural_hair_color_blond") == 1 then
                do local _g = H.safe_id('mutation', H.var_str("context", nil, ctx, "trait_id", "")); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, "blond") end end
            else
                if H.char_has_trait(H.u(ctx), "natural_hair_color_brown") == 1 then
                    do local _g = H.safe_id('mutation', H.var_str("context", nil, ctx, "trait_id", "")); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, "brown") end end
                else
                    if H.char_has_trait(H.u(ctx), "natural_hair_color_gray") == 1 then
                        do local _g = H.safe_id('mutation', H.var_str("context", nil, ctx, "trait_id", "")); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, "gray") end end
                    else
                        if H.char_has_trait(H.u(ctx), "natural_hair_color_red") == 1 then
                            do local _g = H.safe_id('mutation', H.var_str("context", nil, ctx, "trait_id", "")); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, "red") end end
                        else
                            if H.char_has_trait(H.u(ctx), "natural_hair_color_white") == 1 then
                                do local _g = H.safe_id('mutation', H.var_str("context", nil, ctx, "trait_id", "")); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g, "white") end end
                            end
                        end
                    end
                end
            end
        end
        return true
    end
    return false
    end
    EOC["reset_natural_hair_color"] = eoc_reset_natural_hair_color

    COND["quadraphract_setup"] = function(ctx)
        return H.var_num(H.u(ctx), "setup") ~= 1
    end

    eoc_quadraphract_setup = function(ctx)
    if H.var_num(H.u(ctx), "setup") ~= 1 then
        eoc_avatar_sees_quadraphract_setup(H.sub_ctx(ctx))
        H.set_var("context", nil, ctx, "quad_uid", services.random.native_int(0, H.round_half_away(1200)))
        H.set_var("actor", H.u(ctx), ctx, "quad_uid", (ctx:get_number("quad_uid") or 0))
        H.set_var("actor", H.u(ctx), ctx, "setup", 1)
        do local _cs = H.creature_snap(H.u(ctx)); local _mg = H.safe_id('monster', "mon_yrax_quadraphract_leg") or H.safe_id('monster_group', "mon_yrax_quadraphract_leg"); if _cs and _mg then local _sr = services.spawns.population(_mg, _cs.position, { count = 4, min_radius = 1, max_radius = 1 }); 
        end end
        do local _cs = H.creature_snap(H.u(ctx)); if _cs then local _mr = services.monsters.nearby(_cs.position, 2, { H.safe_id('monster', "mon_yrax_quadraphract_leg") }); for _, _m in ipairs((_mr.ok and _mr.value) or {}) do for _, _eid in ipairs({ "quadraphract_leg_assign" }) do H.run_eoc(_eid, ctx, nil, _m, ctx.u) end end end end
        H.set_var("actor", H.u(ctx), ctx, "timer_quadraphract_deltas", services.turn())
        H.set_var("actor", H.u(ctx), ctx, "timer_quadraphract_smoke", services.turn())
        return true
    end
    return false
    end
    EOC["quadraphract_setup"] = eoc_quadraphract_setup

    COND["eoc_quadraphract_smoke"] = function(ctx)
        return (H.time_since(H.var_num_opt(H.u(ctx), "timer_quadraphract_smoke"), 1) > 40)
    end

    eoc_quadraphract_smoke = function(ctx)
    if H.time_since(H.var_num_opt(H.u(ctx), "timer_quadraphract_smoke"), 1) > 40 then
        H.set_var("actor", H.u(ctx), ctx, "timer_quadraphract_smoke", services.turn())
        H.eoc_cast_spell(H.u(ctx), "quadraphract_smoke_mortar", false, nil)
        eoc_avatar_sees_quadraphract_smoke(H.sub_ctx(ctx))
        return true
    end
    return false
    end
    EOC["eoc_quadraphract_smoke"] = eoc_quadraphract_smoke

    EOC["bio_black_hair_dye"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You adjust the color of your artificial hair.")), "neutral")
    eoc_bio_change_hair_color(H.sub_ctx(ctx, { ["color_id"] = "black" }))
    return true
    end

    EOC["bio_blond_hair_dye"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You adjust the color of your artificial hair.")), "neutral")
    eoc_bio_change_hair_color(H.sub_ctx(ctx, { ["color_id"] = "blond" }))
    return true
    end

    EOC["bio_blue_hair_dye"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You adjust the color of your artificial hair.")), "neutral")
    eoc_bio_change_hair_color(H.sub_ctx(ctx, { ["color_id"] = "blue" }))
    return true
    end

    EOC["bio_brown_hair_dye"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You adjust the color of your artificial hair.")), "neutral")
    eoc_bio_change_hair_color(H.sub_ctx(ctx, { ["color_id"] = "brown" }))
    return true
    end

    EOC["bio_gray_hair_dye"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You adjust the color of your artificial hair.")), "neutral")
    eoc_bio_change_hair_color(H.sub_ctx(ctx, { ["color_id"] = "gray" }))
    return true
    end

    EOC["bio_green_hair_dye"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You adjust the color of your artificial hair.")), "neutral")
    eoc_bio_change_hair_color(H.sub_ctx(ctx, { ["color_id"] = "green" }))
    return true
    end

    EOC["bio_pink_hair_dye"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You adjust the color of your artificial hair.")), "neutral")
    eoc_bio_change_hair_color(H.sub_ctx(ctx, { ["color_id"] = "pink" }))
    return true
    end

    EOC["bio_red_hair_dye"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You adjust the color of your artificial hair.")), "neutral")
    eoc_bio_change_hair_color(H.sub_ctx(ctx, { ["color_id"] = "red" }))
    return true
    end

    EOC["bio_white_hair_dye"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You adjust the color of your artificial hair.")), "neutral")
    eoc_bio_change_hair_color(H.sub_ctx(ctx, { ["color_id"] = "white" }))
    return true
    end

    COND["bio_noise"] = function(ctx)
        return H.char_has_bionic(H.u(ctx), "bio_noise") and (not (H.has_effect(H.u(ctx), "narcosis")))
    end

    EOC["bio_noise"] = function(ctx)
    if H.char_has_bionic(H.u(ctx), "bio_noise") and (not (H.has_effect(H.u(ctx), "narcosis"))) then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then services.sound.emit(_p, 60, "movement", ctx:expand_text(services.translate("Crackle!")), false) end end
        eoc_bio_noise_hearing(H.sub_ctx(ctx))
        eoc_bio_noise_deaf(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["bio_noise_quiet_burn"] = function(ctx)
        return ((H.char_has_bionic(H.u(ctx), "bio_ethanol") or H.char_has_bionic(H.u(ctx), "bio_lampoil")) and services.random.native_probability(1, (480)) and (not (H.has_effect(H.u(ctx), "effect_bio_noise_quiet_burn_cooldown")))) == true
    end

    EOC["bio_noise_quiet_burn"] = function(ctx)
    if (H.char_has_bionic(H.u(ctx), "bio_ethanol") or H.char_has_bionic(H.u(ctx), "bio_lampoil")) and services.random.native_probability(1, (480)) and (not (H.has_effect(H.u(ctx), "effect_bio_noise_quiet_burn_cooldown"))) then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then services.sound.emit(_p, 6, "movement", ctx:expand_text(services.translate("Hiss!!!")), false) end end
        H.eoc_add_effect(H.u(ctx), "effect_bio_noise_quiet_burn_cooldown", 600, nil, nil, nil)
        eoc_bio_noise_quiet_burn_hearing(H.sub_ctx(ctx))
        eoc_bio_noise_quiet_burn_deaf(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["bio_noise_digestive"] = function(ctx)
        return (H.char_has_bionic(H.u(ctx), "bio_metabolics") and services.random.native_probability(1, (1800)) and (not (H.has_effect(H.u(ctx), "effect_bio_noise_digestive_cooldown")))) == true
    end

    EOC["bio_noise_digestive"] = function(ctx)
    if H.char_has_bionic(H.u(ctx), "bio_metabolics") and services.random.native_probability(1, (1800)) and (not (H.has_effect(H.u(ctx), "effect_bio_noise_digestive_cooldown"))) then
        do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if _p then services.sound.emit(_p, 14, "movement", ctx:expand_text(services.translate("*STOMACH GURGLING NOISES*")), false) end end
        H.eoc_add_effect(H.u(ctx), "effect_bio_noise_digestive_cooldown", 600, nil, nil, nil)
        eoc_bio_noise_quiet_digestive_hearing(H.sub_ctx(ctx))
        eoc_bio_noise_quiet_digestive_deaf(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["changing_mutate2"] = function(ctx)
        return H.char_vitamin(H.u(ctx), "mutagen") >= 300
    end

    eoc_changing_mutate2 = function(ctx)
    if H.char_vitamin(H.u(ctx), "mutagen") >= 300 then
        services.messages.add(ctx:expand_text(services.translate("You feel a deep, churning sensation fill your body.")), "mixed")
        if H.u(ctx) then services.mutations.mutate(H.u(ctx), 0, true) end
        do local _a, _v = H.u(ctx), "mutagen"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 60; local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = services.random.native_int(0, H.round_half_away(80)); local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        return true
    else
        eoc_changing_reqs_not_met(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["changing_mutate2"] = eoc_changing_mutate2

    COND["eoc_start_update_quadraphract_walkers"] = function(ctx)
        return H.global_var_num("updating_quadraphracts") ~= 1
    end

    eoc_start_update_quadraphract_walkers = function(ctx)
    if H.global_var_num("updating_quadraphracts") ~= 1 then
        eoc_update_quadraphract_walkers(H.sub_ctx(ctx))
        return true
    end
    return false
    end
    EOC["eoc_start_update_quadraphract_walkers"] = eoc_start_update_quadraphract_walkers

    COND["EOC_bio_adrenaline"] = function(ctx)
        return H.has_effect(H.u(ctx), "adrenaline")
    end

    EOC["EOC_bio_adrenaline"] = function(ctx)
    if H.has_effect(H.u(ctx), "adrenaline") then
        services.messages.add(ctx:expand_text(services.translate("Safeguards kicks in, and the bionic refuses to activate!")), "bad")
        eoc_refund_power(H.sub_ctx(ctx))
        return true
    else
        H.eoc_add_effect(H.u(ctx), "adrenaline", 1200, nil, nil, nil)
        return false
    end
    end

    EOC["EOC_BIOLUM3_activated"] = function(ctx)
    eoc_generic_spell_mutation(H.sub_ctx(ctx, { ["prep_time"] = 3, ["spell_to_cast"] = "spell_spit_flare", ["message_success"] = services.translate("You launch a glob of bioluminescent material!"), ["message_fail"] = services.translate("Your body is too starved to activate your bioluminescent flare.") }))
    return true
    end

    COND["use_hair_dye_kit"] = function(ctx)
        return (not (H.char_has_trait(H.u(ctx), "EXODII_BODY_1") == 1)) and (not (H.char_has_trait(H.u(ctx), "EXODII_BODY_1b") == 1)) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmlens")))
    end

    EOC["use_hair_dye_kit"] = function(ctx)
    if (not (H.char_has_trait(H.u(ctx), "EXODII_BODY_1") == 1)) and (not (H.char_has_trait(H.u(ctx), "EXODII_BODY_1b") == 1)) and (not (H.char_has_bionic(H.u(ctx), "bio_robofac_xmlens"))) then
        do
            local _choices, _targets = {}, {}
            do local _en = (E.cond["black_hair_dye"] == nil or E.cond["black_hair_dye"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Black Dye")), description = ctx:expand_text(services.translate("Dye your hair black.")), enabled = _en, hotkey = "1" }); _targets[tostring(1)] = "black_hair_dye" end end
            do local _en = (E.cond["blond_hair_dye"] == nil or E.cond["blond_hair_dye"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Blond Dye")), description = ctx:expand_text(services.translate("Dye your hair blond.")), enabled = _en, hotkey = "2" }); _targets[tostring(2)] = "blond_hair_dye" end end
            do local _en = (E.cond["blue_hair_dye"] == nil or E.cond["blue_hair_dye"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(3), label = ctx:expand_text(services.translate("Blue Dye")), description = ctx:expand_text(services.translate("Dye your hair blue.")), enabled = _en, hotkey = "3" }); _targets[tostring(3)] = "blue_hair_dye" end end
            do local _en = (E.cond["brown_hair_dye"] == nil or E.cond["brown_hair_dye"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(4), label = ctx:expand_text(services.translate("Brown Dye")), description = ctx:expand_text(services.translate("Dye your hair brown.")), enabled = _en, hotkey = "4" }); _targets[tostring(4)] = "brown_hair_dye" end end
            do local _en = (E.cond["gray_hair_dye"] == nil or E.cond["gray_hair_dye"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(5), label = ctx:expand_text(services.translate("Gray Dye")), description = ctx:expand_text(services.translate("Dye your hair gray.")), enabled = _en, hotkey = "5" }); _targets[tostring(5)] = "gray_hair_dye" end end
            do local _en = (E.cond["green_hair_dye"] == nil or E.cond["green_hair_dye"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(6), label = ctx:expand_text(services.translate("Green Dye")), description = ctx:expand_text(services.translate("Dye your hair green.")), enabled = _en, hotkey = "6" }); _targets[tostring(6)] = "green_hair_dye" end end
            do local _en = (E.cond["red_hair_dye"] == nil or E.cond["red_hair_dye"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(7), label = ctx:expand_text(services.translate("Red Dye")), description = ctx:expand_text(services.translate("Dye your hair red.")), enabled = _en, hotkey = "7" }); _targets[tostring(7)] = "red_hair_dye" end end
            do local _en = (E.cond["pink_hair_dye"] == nil or E.cond["pink_hair_dye"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(8), label = ctx:expand_text(services.translate("Pink Dye")), description = ctx:expand_text(services.translate("Dye your hair pink.")), enabled = _en, hotkey = "8" }); _targets[tostring(8)] = "pink_hair_dye" end end
            do local _en = (E.cond["white_hair_dye"] == nil or E.cond["white_hair_dye"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(9), label = ctx:expand_text(services.translate("White Dye")), description = ctx:expand_text(services.translate("Dye your hair white.")), enabled = _en, hotkey = "9" }); _targets[tostring(9)] = "white_hair_dye" end end
            do local _en = (E.cond["EOC_NONE"] == nil or E.cond["EOC_NONE"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(10), label = ctx:expand_text(services.translate("Nevermind")), description = ctx:expand_text(services.translate("Don't do anything.")), enabled = _en, hotkey = "0" }); _targets[tostring(10)] = "EOC_NONE" end end
            if #_choices > 0 then
                local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = false })
                if _res and _res.accepted and _res.id and _targets[_res.id] then
                    H.run_eoc(_targets[_res.id], ctx)
                end
            end
        end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You don't have any hair to dye!")), "neutral")
        return false
    end
    end

    COND["EOC_hair_growth_tracking"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "natural_hair_growth") == 1
    end

    EOC["EOC_hair_growth_tracking"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "natural_hair_growth") == 1 then
        if H.char_has_trait(H.u(ctx), "hair_buzzcut") == 1 then
            H.lose_trait(H.u(ctx), "hair_buzzcut")
            eoc_reset_natural_hair_color(H.sub_ctx(ctx, { ["trait_id"] = "hair_crewcut" }))
        else
            if H.char_has_trait(H.u(ctx), "hair_crewcut") == 1 then
                H.lose_trait(H.u(ctx), "hair_crewcut")
                eoc_reset_natural_hair_color(H.sub_ctx(ctx, { ["trait_id"] = "hair_short" }))
            else
                if (H.char_has_trait(H.u(ctx), "hair_short") == 1) or (H.char_has_trait(H.u(ctx), "hair_short_no_fringe") == 1) or (H.char_has_trait(H.u(ctx), "hair_short_over_eye") == 1) or (H.char_has_trait(H.u(ctx), "hair_modern") == 1) or (H.char_has_trait(H.u(ctx), "hair_detective") == 1) then
                    H.lose_trait(H.u(ctx), "hair_short")
                    H.lose_trait(H.u(ctx), "hair_short_no_fringe")
                    H.lose_trait(H.u(ctx), "hair_short_over_eye")
                    H.lose_trait(H.u(ctx), "hair_modern")
                    H.lose_trait(H.u(ctx), "hair_detective")
                    eoc_reset_natural_hair_color(H.sub_ctx(ctx, { ["trait_id"] = "hair_medium" }))
                else
                    if (H.char_has_trait(H.u(ctx), "hair_medium") == 1) or (H.char_has_trait(H.u(ctx), "hair_puff") == 1) or (H.char_has_trait(H.u(ctx), "hair_beaded") == 1) or (H.char_has_trait(H.u(ctx), "hair_curls") == 1) then
                        H.lose_trait(H.u(ctx), "hair_medium")
                        H.lose_trait(H.u(ctx), "hair_puff")
                        H.lose_trait(H.u(ctx), "hair_beaded")
                        H.lose_trait(H.u(ctx), "hair_curls")
                        eoc_reset_natural_hair_color(H.sub_ctx(ctx, { ["trait_id"] = "hair_long" }))
                    else
                        if H.char_has_trait(H.u(ctx), "hair_mohawk") == 1 then
                            H.lose_trait(H.u(ctx), "hair_mohawk")
                            eoc_reset_natural_hair_color(H.sub_ctx(ctx, { ["trait_id"] = "hair_long_mohawk" }))
                        else
                            if (H.char_has_trait(H.u(ctx), "hair_super_princess") == 1) or (H.char_has_trait(H.u(ctx), "hair_long_mohawk") == 1) or (H.char_has_trait(H.u(ctx), "hair_long") == 1) or (H.char_has_trait(H.u(ctx), "hair_long_over_eye") == 1) or (H.char_has_trait(H.u(ctx), "hair_mullet") == 1) or (H.char_has_trait(H.u(ctx), "hair_bun") == 1) then
                                H.lose_trait(H.u(ctx), "hair_super_princess")
                                H.lose_trait(H.u(ctx), "hair_long_mohawk")
                                H.lose_trait(H.u(ctx), "hair_long")
                                H.lose_trait(H.u(ctx), "hair_long_over_eye")
                                H.lose_trait(H.u(ctx), "hair_mullet")
                                H.lose_trait(H.u(ctx), "hair_bun")
                                eoc_reset_natural_hair_color(H.sub_ctx(ctx, { ["trait_id"] = "hair_messy" }))
                            else
                                if (H.char_has_trait(H.u(ctx), "hair_messy") == 1) or (H.char_has_trait(H.u(ctx), "hair_punk_long") == 1) then
                                    H.lose_trait(H.u(ctx), "hair_messy")
                                    H.lose_trait(H.u(ctx), "hair_punk_long")
                                    eoc_reset_natural_hair_color(H.sub_ctx(ctx, { ["trait_id"] = "hair_very_long" }))
                                else
                                    if (H.char_has_trait(H.u(ctx), "hair_very_long") == 1) or (H.char_has_trait(H.u(ctx), "hair_twintails") == 1) or (H.char_has_trait(H.u(ctx), "hair_braid") == 1) then
                                        H.lose_trait(H.u(ctx), "hair_very_long")
                                        H.lose_trait(H.u(ctx), "hair_twintails")
                                        H.lose_trait(H.u(ctx), "hair_braid")
                                        eoc_reset_natural_hair_color(H.sub_ctx(ctx, { ["trait_id"] = "hair_extremely_long" }))
                                    else
                                        if H.char_has_trait(H.u(ctx), "hair_extremely_long") == 1 then
                                            H.lose_trait(H.u(ctx), "hair_extremely_long")
                                            eoc_reset_natural_hair_color(H.sub_ctx(ctx, { ["trait_id"] = "hair_body_length" }))
                                        end
                                    end
                                end
                            end
                        end
                    end
                end
            end
        end
        return true
    end
    return false
    end

    eoc_quadraphract_combat_strategy = function(ctx)
    do
        local switch_val = H.mons_nearby(H.u(ctx), {  }, 10, nil)
        if switch_val == 6 then
            eoc_quadraphract_deltas(H.sub_ctx(ctx))
        elseif switch_val == 15 then
            H.eoc_cast_spell(H.u(ctx), "overcharge_yrax", false, nil)
            eoc_quadraphract_deltas(H.sub_ctx(ctx))
        end
    end
    do
        local switch_val = H.mons_nearby(H.u(ctx), {  }, 30, nil)
        if switch_val == 20 then
            eoc_quadraphract_smoke(H.sub_ctx(ctx))
        end
    end
    return true
    end
    EOC["quadraphract_combat_strategy"] = eoc_quadraphract_combat_strategy

    EOC["bio_use_hair_dye_kit"] = function(ctx)
    do
        local _choices, _targets = {}, {}
        do local _en = (E.cond["bio_black_hair_dye"] == nil or E.cond["bio_black_hair_dye"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Black")), description = ctx:expand_text(services.translate("Make your artificial hair black.")), enabled = _en, hotkey = "1" }); _targets[tostring(1)] = "bio_black_hair_dye" end end
        do local _en = (E.cond["bio_blond_hair_dye"] == nil or E.cond["bio_blond_hair_dye"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Blond")), description = ctx:expand_text(services.translate("Make your artificial hair blond.")), enabled = _en, hotkey = "2" }); _targets[tostring(2)] = "bio_blond_hair_dye" end end
        do local _en = (E.cond["bio_blue_hair_dye"] == nil or E.cond["bio_blue_hair_dye"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(3), label = ctx:expand_text(services.translate("Blue")), description = ctx:expand_text(services.translate("Make your artificial hair blue.")), enabled = _en, hotkey = "3" }); _targets[tostring(3)] = "bio_blue_hair_dye" end end
        do local _en = (E.cond["bio_brown_hair_dye"] == nil or E.cond["bio_brown_hair_dye"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(4), label = ctx:expand_text(services.translate("Brown")), description = ctx:expand_text(services.translate("Make your artificial hair brown.")), enabled = _en, hotkey = "4" }); _targets[tostring(4)] = "bio_brown_hair_dye" end end
        do local _en = (E.cond["bio_gray_hair_dye"] == nil or E.cond["bio_gray_hair_dye"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(5), label = ctx:expand_text(services.translate("Gray")), description = ctx:expand_text(services.translate("Make your artificial hair gray.")), enabled = _en, hotkey = "5" }); _targets[tostring(5)] = "bio_gray_hair_dye" end end
        do local _en = (E.cond["bio_green_hair_dye"] == nil or E.cond["bio_green_hair_dye"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(6), label = ctx:expand_text(services.translate("Green")), description = ctx:expand_text(services.translate("Make your artificial hair green.")), enabled = _en, hotkey = "6" }); _targets[tostring(6)] = "bio_green_hair_dye" end end
        do local _en = (E.cond["bio_red_hair_dye"] == nil or E.cond["bio_red_hair_dye"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(7), label = ctx:expand_text(services.translate("Red")), description = ctx:expand_text(services.translate("Make your artificial hair red.")), enabled = _en, hotkey = "7" }); _targets[tostring(7)] = "bio_red_hair_dye" end end
        do local _en = (E.cond["bio_pink_hair_dye"] == nil or E.cond["bio_pink_hair_dye"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(8), label = ctx:expand_text(services.translate("Pink")), description = ctx:expand_text(services.translate("Make your artificial hair pink.")), enabled = _en, hotkey = "8" }); _targets[tostring(8)] = "bio_pink_hair_dye" end end
        do local _en = (E.cond["bio_white_hair_dye"] == nil or E.cond["bio_white_hair_dye"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(9), label = ctx:expand_text(services.translate("White")), description = ctx:expand_text(services.translate("Make your artificial hair white.")), enabled = _en, hotkey = "9" }); _targets[tostring(9)] = "bio_white_hair_dye" end end
        do local _en = (E.cond["EOC_NONE"] == nil or E.cond["EOC_NONE"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(10), label = ctx:expand_text(services.translate("Nevermind")), description = ctx:expand_text(services.translate("Don't change anything.")), enabled = _en, hotkey = "0" }); _targets[tostring(10)] = "EOC_NONE" end end
        if #_choices > 0 then
            local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = false })
            if _res and _res.accepted and _res.id and _targets[_res.id] then
                H.run_eoc(_targets[_res.id], ctx)
            end
        end
    end
    return true
    end

    COND["changing_mutate"] = function(ctx)
        return H.char_has_flag(H.u(ctx), "CHANGING")
    end

    EOC["changing_mutate"] = function(ctx)
    if H.char_has_flag(H.u(ctx), "CHANGING") then
        eoc_changing_mutate2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    EOC["EOC_QUADRAPHRACT_CONTROL"] = function(ctx)
    eoc_start_update_quadraphract_walkers(H.sub_ctx(ctx))
    eoc_quadraphract_setup(H.sub_ctx(ctx))
    eoc_quadraphract_combat_strategy(H.sub_ctx(ctx))
    return true
    end

    EOC["EOC_bio_nl_hair"] = function(ctx)
    do
        local _choices, _targets = {}, {}
        do local _en = (E.cond["bio_barber_hair"] == nil or E.cond["bio_barber_hair"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Hairstyle")), description = ctx:expand_text(services.translate("Change the length and style of your hair.")), enabled = _en, hotkey = nil }); _targets[tostring(1)] = "bio_barber_hair" end end
        do local _en = (E.cond["bio_barber_beard"] == nil or E.cond["bio_barber_beard"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Facial Hair")), description = ctx:expand_text(services.translate("Change the length and style of your facial hair")), enabled = _en, hotkey = nil }); _targets[tostring(2)] = "bio_barber_beard" end end
        do local _en = (E.cond["bio_use_hair_dye_kit"] == nil or E.cond["bio_use_hair_dye_kit"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(3), label = ctx:expand_text(services.translate("Hair Color")), description = ctx:expand_text(services.translate("Change the color of your hair.")), enabled = _en, hotkey = nil }); _targets[tostring(3)] = "bio_use_hair_dye_kit" end end
        if #_choices > 0 then
            local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Pick an action")), allow_cancel = true })
            if _res and _res.accepted and _res.id and _targets[_res.id] then
                H.run_eoc(_targets[_res.id], ctx)
            end
        end
    end
    return true
    end

end
