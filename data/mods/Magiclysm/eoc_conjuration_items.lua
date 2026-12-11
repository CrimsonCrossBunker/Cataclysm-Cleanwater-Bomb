-- Domain EOC handlers: Magiclysm / eoc_conjuration_items
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_conjure_ups_effect_ammend_item_count
    local eoc_conjure_ups_effect_get_item_count
    local eoc_loves_shiny_objects_followup
    local eoc_player_in_forge
    local eoc_validate_forge
    local eoc_iron_allergy_wearing_iron_followup
    local eoc_iron_allergy_wearing_steel_followup
    local eoc_conjure_ups_effect
    local eoc_conjure_ups_effect_begin
    local eoc_conjure_ups_effect_power_items

    EOC["EOC_CALL_FORAGING_BEETLES"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "mag_summon_mushrooms", false, { min_level = 5 })
    services.messages.add(ctx:expand_text(services.translate("The beetles come swiftly, bearing some mushrooms.")), "good")
    return true
    end

    EOC["EOC_CLASSLESS_CLEAN_CLOTHING_AND_SELF_ITEMS"] = function(ctx)
    H.set_item_flag(H.npc(ctx), "FILTHY", false)
    return true
    end

    COND["EOC_CONJURE_UPS_EFFECT_AMMEND_ITEM_COUNT"] = function(ctx)
        return (H.var_num(H.u(ctx), "technomancer_conjure_ups_powering") >= 1) and (H.var_num(H.u(ctx), "technomancer_conjure_ups_item_count") >= 1) and ((H.var_num(H.u(ctx), "technomancer_conjure_ups_powering") / H.var_num(H.u(ctx), "technomancer_conjure_ups_item_count")) < 1)
    end

    eoc_conjure_ups_effect_ammend_item_count = function(ctx)
    if (H.var_num(H.u(ctx), "technomancer_conjure_ups_powering") >= 1) and (H.var_num(H.u(ctx), "technomancer_conjure_ups_item_count") >= 1) and ((H.var_num(H.u(ctx), "technomancer_conjure_ups_powering") / H.var_num(H.u(ctx), "technomancer_conjure_ups_item_count")) < 1) then
        H.set_var("actor", H.u(ctx), ctx, "technomancer_conjure_ups_item_count", (H.var_num(H.u(ctx), "technomancer_conjure_ups_item_count")) - (1))
        eoc_conjure_ups_effect_ammend_item_count(H.sub_ctx(ctx))
        return true
    end
    return false
    end
    EOC["EOC_CONJURE_UPS_EFFECT_AMMEND_ITEM_COUNT"] = eoc_conjure_ups_effect_ammend_item_count

    eoc_conjure_ups_effect_get_item_count = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { {  } }, { "EOC_CONJURE_UPS_EFFECT_GET_ITEM_COUNT_2" }, {  })
    return true
    end
    EOC["EOC_CONJURE_UPS_EFFECT_GET_ITEM_COUNT"] = eoc_conjure_ups_effect_get_item_count

    EOC["EOC_CONJURE_UPS_EFFECT_GET_ITEM_COUNT_2"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "technomancer_conjure_ups_item_count", (H.var_num(H.u(ctx), "technomancer_conjure_ups_item_count")) + (1))
    return true
    end

    COND["EOC_CONJURE_UPS_EFFECT_POWER_ITEMS_DISTRIBUTION"] = function(ctx)
        return H.var_num(H.u(ctx), "technomancer_conjure_ups_powering") >= 1
    end

    EOC["EOC_CONJURE_UPS_EFFECT_POWER_ITEMS_DISTRIBUTION"] = function(ctx)
    if H.var_num(H.u(ctx), "technomancer_conjure_ups_powering") >= 1 then
        if H.var_num(H.u(ctx), "technomancer_conjure_ups_max_indv_power") >= 1 then
            H.set_var("actor", H.u(ctx), ctx, "technomancer_conjure_ups_powering_used", math.min((H.char_bionic_power(H.npc(ctx), "power_max") - H.char_bionic_power(H.npc(ctx), "power")), H.var_num(H.u(ctx), "technomancer_conjure_ups_max_indv_power")))
        else
            H.set_var("actor", H.u(ctx), ctx, "technomancer_conjure_ups_powering_used", math.min((H.char_bionic_power(H.npc(ctx), "power_max") - H.char_bionic_power(H.npc(ctx), "power")), H.var_num(H.u(ctx), "technomancer_conjure_ups_powering")))
        end
        H.set_var("actor", H.u(ctx), ctx, "technomancer_conjure_ups_powering_used", math.min((H.char_bionic_power(H.npc(ctx), "power_max") - H.char_bionic_power(H.npc(ctx), "power")), H.var_num(H.u(ctx), "technomancer_conjure_ups_max_indv_power")))
        H.set_bionic_power(H.npc(ctx), H.var_num(H.u(ctx), "technomancer_conjure_ups_powering_used"), "+=")
        H.set_var("actor", H.u(ctx), ctx, "technomancer_conjure_ups_powering", (H.var_num(H.u(ctx), "technomancer_conjure_ups_powering")) - (H.var_num(H.u(ctx), "technomancer_conjure_ups_powering_used")))
        return true
    end
    return false
    end

    EOC["EOC_CONJURE_UPS_REMOVER"] = function(ctx)
    H.remove_item(H.u(ctx), "technomancer_summoned_ups")
    H.remove_item(H.u(ctx), "technomancer_summoned_ups_2")
    H.remove_item(H.u(ctx), "technomancer_summoned_ups_3")
    H.remove_item(H.u(ctx), "technomancer_summoned_ups_4")
    H.remove_item(H.u(ctx), "technomancer_summoned_ups_5")
    H.remove_item(H.u(ctx), "technomancer_summoned_ups_6")
    return true
    end

    COND["EOC_DISJUNCTION_REMOVE_ITEMS"] = function(ctx)
        return ("effect_disjunction" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["EOC_DISJUNCTION_REMOVE_ITEMS"] = function(ctx)
    if "effect_disjunction" == (H.var_str("context", nil, ctx, "effect", "")) then
        H.remove_item(H.u(ctx), "decaying_boneclub")
        H.remove_item(H.u(ctx), "tentacle_whip")
        H.remove_item(H.u(ctx), "fleshpouch")
        H.remove_item(H.u(ctx), "aura_caustic")
        H.remove_item(H.u(ctx), "item_biomancer_scalpel_fingers")
        H.lose_trait(H.u(ctx), "BIO_LASHING_TENTACLES")
        H.lose_trait(H.u(ctx), "BIOMANCER_EAT_TONS_OF_FOOD_01")
        H.lose_trait(H.u(ctx), "BIOMANCER_EAT_TONS_OF_FOOD_02")
        H.lose_trait(H.u(ctx), "BIOMANCER_EAT_TONS_OF_FOOD_03")
        H.lose_trait(H.u(ctx), "BIOMANCER_EAT_TONS_OF_FOOD_04")
        H.lose_trait(H.u(ctx), "BIOMANCER_EAT_TONS_OF_FOOD_05")
        H.remove_item(H.u(ctx), "druid_recurve")
        H.remove_item(H.u(ctx), "druid_naturearrows1")
        H.remove_item(H.u(ctx), "druid_quiver")
        H.remove_item(H.u(ctx), "druid_quiver_plus")
        H.remove_item(H.u(ctx), "aura_feral")
        H.remove_item(H.u(ctx), "aura_feral_plus")
        H.remove_item(H.u(ctx), "druid_bandages")
        H.remove_item(H.u(ctx), "arrow_druid")
        H.remove_item(H.u(ctx), "aura_bearmantle")
        H.remove_item(H.u(ctx), "druid_bramble_spear_item")
        H.remove_item(H.u(ctx), "aura_druid_breathing_water")
        H.remove_item(H.u(ctx), "aura_druid_waterwalk")
        H.remove_item(H.u(ctx), "stonefist")
        H.remove_item(H.u(ctx), "aura_stoneskin")
        H.remove_item(H.u(ctx), "eshaper_hammer")
        H.remove_item(H.u(ctx), "eshaper_pickaxe")
        H.remove_item(H.u(ctx), "eshaper_ax")
        H.remove_item(H.u(ctx), "eshaper_knife")
        H.remove_item(H.u(ctx), "eshaper_shovel")
        H.remove_item(H.u(ctx), "finger_firelighter")
        H.remove_item(H.u(ctx), "ice_gliders")
        H.remove_item(H.u(ctx), "item_kelvinist_frozen_heart")
        H.remove_item(H.u(ctx), "shield_ice")
        H.remove_item(H.u(ctx), "armor_frost")
        H.remove_item(H.u(ctx), "flamesword")
        H.remove_item(H.u(ctx), "jar_3l_force")
        H.remove_item(H.u(ctx), "impactsling")
        H.remove_item(H.u(ctx), "stormhammer")
        H.remove_item(H.u(ctx), "stormglove")
        H.remove_item(H.u(ctx), "electric_lighter")
        H.remove_item(H.u(ctx), "flask_ethereal_rebreather")
        H.remove_item(H.u(ctx), "item_armor_magus_mage_conjured_armor")
        H.remove_item(H.u(ctx), "magic_lamp")
        H.remove_item(H.u(ctx), "technomancer_summoned_radio")
        H.remove_item(H.u(ctx), "technomancer_welder")
        H.remove_item(H.u(ctx), "technomancer_far_sight_lens")
        H.remove_item(H.u(ctx), "druid_thorn_skin_item")
        H.remove_item(H.u(ctx), "bonespear")
        H.remove_item(H.u(ctx), "longsword_holy")
        H.remove_item(H.u(ctx), "technomancer_summoned_ups")
        H.remove_item(H.u(ctx), "alchemist_bomb")
        H.remove_item(H.u(ctx), "alchemist_mine")
        H.remove_item(H.u(ctx), "artificer_toolkit")
        H.remove_item(H.u(ctx), "demon_possession_aura")
        H.remove_item(H.u(ctx), "aura_auroral_guard")
        H.remove_item(H.u(ctx), "holy_shield")
        H.remove_item(H.u(ctx), "longsword_judgement")
        H.remove_item(H.u(ctx), "flarewhip")
        H.remove_item(H.u(ctx), "force_magical_armor")
        H.remove_item(H.u(ctx), "subzero_talons")
        H.remove_item(H.u(ctx), "aura_cold_energy")
        H.remove_item(H.u(ctx), "pocket_sun")
        H.remove_item(H.u(ctx), "thought_shield_item")
        H.remove_item(H.u(ctx), "thought_shield_plus_item")
        return true
    end
    return false
    end

    COND["EOC_DISPEL_MAGIC_REMOVE_ITEMS"] = function(ctx)
        return ("effect_dispel_magic" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["EOC_DISPEL_MAGIC_REMOVE_ITEMS"] = function(ctx)
    if "effect_dispel_magic" == (H.var_str("context", nil, ctx, "effect", "")) then
        H.remove_item(H.u(ctx), "decaying_boneclub")
        H.remove_item(H.u(ctx), "tentacle_whip")
        H.remove_item(H.u(ctx), "fleshpouch")
        H.remove_item(H.u(ctx), "aura_caustic")
        H.remove_item(H.u(ctx), "item_biomancer_scalpel_fingers")
        H.lose_trait(H.u(ctx), "BIO_LASHING_TENTACLES")
        H.lose_trait(H.u(ctx), "BIOMANCER_EAT_TONS_OF_FOOD_01")
        H.lose_trait(H.u(ctx), "BIOMANCER_EAT_TONS_OF_FOOD_02")
        H.lose_trait(H.u(ctx), "BIOMANCER_EAT_TONS_OF_FOOD_03")
        H.lose_trait(H.u(ctx), "BIOMANCER_EAT_TONS_OF_FOOD_04")
        H.lose_trait(H.u(ctx), "BIOMANCER_EAT_TONS_OF_FOOD_05")
        H.remove_item(H.u(ctx), "druid_recurve")
        H.remove_item(H.u(ctx), "druid_naturearrows1")
        H.remove_item(H.u(ctx), "druid_quiver")
        H.remove_item(H.u(ctx), "druid_quiver_plus")
        H.remove_item(H.u(ctx), "aura_feral")
        H.remove_item(H.u(ctx), "aura_feral_plus")
        H.remove_item(H.u(ctx), "druid_bandages")
        H.remove_item(H.u(ctx), "arrow_druid")
        H.remove_item(H.u(ctx), "aura_bearmantle")
        H.remove_item(H.u(ctx), "druid_bramble_spear_item")
        H.remove_item(H.u(ctx), "aura_druid_breathing_water")
        H.remove_item(H.u(ctx), "aura_druid_waterwalk")
        H.remove_item(H.u(ctx), "stonefist")
        H.remove_item(H.u(ctx), "aura_stoneskin")
        H.remove_item(H.u(ctx), "eshaper_hammer")
        H.remove_item(H.u(ctx), "eshaper_pickaxe")
        H.remove_item(H.u(ctx), "eshaper_ax")
        H.remove_item(H.u(ctx), "eshaper_knife")
        H.remove_item(H.u(ctx), "eshaper_shovel")
        H.remove_item(H.u(ctx), "finger_firelighter")
        H.remove_item(H.u(ctx), "ice_gliders")
        H.remove_item(H.u(ctx), "shield_ice")
        H.remove_item(H.u(ctx), "armor_frost")
        H.remove_item(H.u(ctx), "flamesword")
        H.remove_item(H.u(ctx), "jar_3l_force")
        H.remove_item(H.u(ctx), "impactsling")
        H.remove_item(H.u(ctx), "stormhammer")
        H.remove_item(H.u(ctx), "stormglove")
        H.remove_item(H.u(ctx), "electric_lighter")
        H.remove_item(H.u(ctx), "flask_ethereal_rebreather")
        H.remove_item(H.u(ctx), "item_armor_magus_mage_conjured_armor")
        H.remove_item(H.u(ctx), "item_armor_magus_mage_conjured_armor")
        H.remove_item(H.u(ctx), "magic_lamp")
        H.remove_item(H.u(ctx), "technomancer_summoned_radio")
        H.remove_item(H.u(ctx), "technomancer_welder")
        H.remove_item(H.u(ctx), "technomancer_far_sight_lens")
        H.remove_item(H.u(ctx), "thought_shield_item")
        return true
    end
    return false
    end

    COND["EOC_DUST_REBORN_2"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "DUST_REBORN") == 1
    end

    EOC["EOC_DUST_REBORN_2"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "DUST_REBORN") == 1 then
        H.teleport_to_var(ctx, "actor", H.u(ctx), "dust_reborn_teleport")
        H.lose_trait(H.u(ctx), "DUST_REBORN")
        local _a11 = H.u(ctx)
        if _a11 then services.characters.adjust(_a11, { pain = math.floor((0) - (H.char_pain(_a11))) }) end
        H.set_char_val_extra(H.u(ctx), "thirst", 0, "=")
        H.set_char_val_extra(H.u(ctx), "rad", 0, "=")
        H.adjust_vitamin(H.u(ctx), "bad_food", 0, "=")
        H.adjust_vitamin(H.u(ctx), "blood", 0, "=")
        H.adjust_vitamin(H.u(ctx), "calcium", 0, "=")
        H.adjust_vitamin(H.u(ctx), "instability", 0, "=")
        H.adjust_vitamin(H.u(ctx), "iron", 0, "=")
        H.adjust_vitamin(H.u(ctx), "mutagen", 0, "=")
        H.adjust_vitamin(H.u(ctx), "mutagen_alpha", 0, "=")
        H.adjust_vitamin(H.u(ctx), "mutagen_batrachian", 0, "=")
        H.adjust_vitamin(H.u(ctx), "mutagen_beast", 0, "=")
        H.adjust_vitamin(H.u(ctx), "mutagen_bird", 0, "=")
        H.adjust_vitamin(H.u(ctx), "mutagen_cattle", 0, "=")
        H.adjust_vitamin(H.u(ctx), "mutagen_cephalopod", 0, "=")
        H.adjust_vitamin(H.u(ctx), "mutagen_chelator", 0, "=")
        H.adjust_vitamin(H.u(ctx), "mutagen_chimera", 0, "=")
        H.adjust_vitamin(H.u(ctx), "mutagen_elfa", 0, "=")
        H.adjust_vitamin(H.u(ctx), "mutagen_feline", 0, "=")
        H.adjust_vitamin(H.u(ctx), "mutagen_fish", 0, "=")
        H.adjust_vitamin(H.u(ctx), "mutagen_gastropod", 0, "=")
        H.adjust_vitamin(H.u(ctx), "mutagen_human", 0, "=")
        H.adjust_vitamin(H.u(ctx), "mutagen_insect", 0, "=")
        H.adjust_vitamin(H.u(ctx), "mutagen_lizard", 0, "=")
        H.adjust_vitamin(H.u(ctx), "mutagen_lupine", 0, "=")
        H.adjust_vitamin(H.u(ctx), "mutagen_medical", 0, "=")
        H.adjust_vitamin(H.u(ctx), "mutagen_mouse", 0, "=")
        H.adjust_vitamin(H.u(ctx), "mutagen_plant", 0, "=")
        H.adjust_vitamin(H.u(ctx), "mutagen_rabbit", 0, "=")
        H.adjust_vitamin(H.u(ctx), "mutagen_raptor", 0, "=")
        H.adjust_vitamin(H.u(ctx), "mutagen_rat", 0, "=")
        H.adjust_vitamin(H.u(ctx), "mutagen_slime", 0, "=")
        H.adjust_vitamin(H.u(ctx), "mutagen_spider", 0, "=")
        H.adjust_vitamin(H.u(ctx), "mutagen_troglobite", 0, "=")
        H.adjust_vitamin(H.u(ctx), "mutagen_ursine", 0, "=")
        H.adjust_vitamin(H.u(ctx), "mutagenic_slurry", 0, "=")
        H.adjust_vitamin(H.u(ctx), "mutant_toxin", 0, "=")
        H.adjust_vitamin(H.u(ctx), "redcells", 0, "=")
        H.adjust_vitamin(H.u(ctx), "vitC", 0, "=")
        return true
    end
    return false
    end

    COND["EOC_FORGE_LOCKDOWN"] = function(ctx)
        return not (H.char_has_trait(H.u(ctx), "VAULT_DEFENDER") == 1)
    end

    EOC["EOC_FORGE_LOCKDOWN"] = function(ctx)
    if not (H.char_has_trait(H.u(ctx), "VAULT_DEFENDER") == 1) then
        H.grant_mutation(H.u(ctx), "MARK_FOR_DEATH_VALZAIN")
        return true
    end
    return false
    end

    COND["EOC_FORGE_RETURN_TELEPORT"] = function(ctx)
        return (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false) and (not ((H.char_has_trait(H.u(ctx), "MUTE") == 1) or (H.char_has_trait(H.u(ctx), "ILLITERATE") == 1)))
    end

    EOC["EOC_FORGE_RETURN_TELEPORT"] = function(ctx)
    if (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false) and (not ((H.char_has_trait(H.u(ctx), "MUTE") == 1) or (H.char_has_trait(H.u(ctx), "ILLITERATE") == 1))) then
        H.teleport_to_var(ctx, "actor", H.u(ctx), "forge_return_point")
        H.consume_item(H.u(ctx), "forge_return_warp_scroll", 1, 0)
        services.messages.add(ctx:expand_text(services.translate("As you recite the incantation the scroll burns away in your hands.  And in the blink of an eye you are suddenly somewhere else.")), "good")
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You need to be able to see, read, and speak to recite the incantation.")), "neutral")
        return false
    end
    end

    EOC["EOC_IRON_ALLERGY_WEARING_IRON_RESULT_FALSE"] = function(ctx)
    H.remove_effect(H.u(ctx), "effect_iron_allergy_wearing_iron")
    return true
    end

    EOC["EOC_IRON_ALLERGY_WEARING_IRON_RESULT_TRUE"] = function(ctx)
    H.eoc_add_effect(H.u(ctx), "effect_iron_allergy_wearing_iron", -1, nil, nil, nil)
    return true
    end

    EOC["EOC_IRON_ALLERGY_WEARING_STEEL_RESULT_FALSE"] = function(ctx)
    H.remove_effect(H.u(ctx), "effect_iron_allergy_wearing_steel")
    return true
    end

    EOC["EOC_IRON_ALLERGY_WEARING_STEEL_RESULT_TRUE"] = function(ctx)
    H.eoc_add_effect(H.u(ctx), "effect_iron_allergy_wearing_steel", -1, nil, nil, nil)
    return true
    end

    EOC["EOC_LOSE_STAG_BEETLE_BOND"] = function(ctx)
    H.lose_trait(H.u(ctx), "MAG_STAG_BEETLE_BOND")
    services.messages.add(ctx:expand_text(services.translate("Your bond with the stag beetle fades.  Another can answer the call now.")), "good")
    return true
    end

    eoc_loves_shiny_objects_followup = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "shiny_count", 0)
    H.remove_morale(H.u(ctx), "morale_need_shiny_objects")
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { worn_only = true }, { worn_only = true } }, { "EOC_LOVES_SHINY_OBJECTS_FOLLOWUP_TRUE" }, {  })
    services.messages.add(ctx:expand_text(services.translate("You have <u_val:shiny_count> shiny objects.")), "debug")
    if H.var_num(H.u(ctx), "shiny_count") < 6 then
        do local _g = H.safe_id('morale', "morale_need_shiny_objects"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, math.floor(((-30) + (H.var_num(H.u(ctx), "shiny_count") * 5))), math.floor(((-30) + (H.var_num(H.u(ctx), "shiny_count") * 5))), { duration = services.time.duration_from_turns(604800), decay_start = services.time.duration(30, 'minute') }) end end
    end
    return true
    end
    EOC["EOC_LOVES_SHINY_OBJECTS_FOLLOWUP"] = eoc_loves_shiny_objects_followup

    EOC["EOC_MAGICLYSM_WEARING_RING_OF_SUSTENANCE_FOLLOW_UP_FALSE"] = function(ctx)
    H.remove_effect(H.u(ctx), "effect_mring_sustenance")
    return true
    end

    EOC["EOC_MAGUS_DIAMOND_IMBUEMENT_ITEM"] = function(ctx)
    H.set_item_flag(H.npc(ctx), "DIAMOND", true)
    H.set_item_flag(H.npc(ctx), "DURABLE_MELEE", true)
    H.set_item_flag(H.npc(ctx), "NO_REPAIR", true)
    return true
    end

    EOC["EOC_MAGUS_FAR_HAND_PULL_ITEM"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "magus_far_hand_pull_items", false, { targeted = true })
    return true
    end

    COND["EOC_PLAYER_IN_FORGE"] = function(ctx)
        return (H.char_at_om_location(H.u(ctx), "forge_x0y0z0") or H.char_at_om_location(H.u(ctx), "forge_x1y0z0") or H.char_at_om_location(H.u(ctx), "forge_x2y0z0") or H.char_at_om_location(H.u(ctx), "forge_x3y0z0") or H.char_at_om_location(H.u(ctx), "forge_x0y1z0") or H.char_at_om_location(H.u(ctx), "forge_x1y1z0") or H.char_at_om_location(H.u(ctx), "forge_x2y1z0") or H.char_at_om_location(H.u(ctx), "forge_x3y1z0") or H.char_at_om_location(H.u(ctx), "forge_x0y2z0") or H.char_at_om_location(H.u(ctx), "forge_x1y2z0") or H.char_at_om_location(H.u(ctx), "forge_x2y2z0") or H.char_at_om_location(H.u(ctx), "forge_x3y2z0") or H.char_at_om_location(H.u(ctx), "forge_x0y3z0") or H.char_at_om_location(H.u(ctx), "forge_x1y3z0") or H.char_at_om_location(H.u(ctx), "forge_x2y3z0") or H.char_at_om_location(H.u(ctx), "forge_x3y3z0") or H.char_at_om_location(H.u(ctx), "forge_x0y0z1") or H.char_at_om_location(H.u(ctx), "forge_x1y0z1") or H.char_at_om_location(H.u(ctx), "forge_x2y0z1") or H.char_at_om_location(H.u(ctx), "forge_x3y0z1") or H.char_at_om_location(H.u(ctx), "forge_x0y1z1") or H.char_at_om_location(H.u(ctx), "forge_x1y1z1") or H.char_at_om_location(H.u(ctx), "forge_x2y1z1") or H.char_at_om_location(H.u(ctx), "forge_x3y1z1") or H.char_at_om_location(H.u(ctx), "forge_x0y2z1") or H.char_at_om_location(H.u(ctx), "forge_x1y2z1") or H.char_at_om_location(H.u(ctx), "forge_x2y2z1") or H.char_at_om_location(H.u(ctx), "forge_x3y2z1") or H.char_at_om_location(H.u(ctx), "forge_x0y3z1") or H.char_at_om_location(H.u(ctx), "forge_x1y3z1") or H.char_at_om_location(H.u(ctx), "forge_x2y3z1") or H.char_at_om_location(H.u(ctx), "forge_x3y3z1") or H.char_at_om_location(H.u(ctx), "forge_x0y0z2") or H.char_at_om_location(H.u(ctx), "forge_x1y0z2") or H.char_at_om_location(H.u(ctx), "forge_x2y0z2") or H.char_at_om_location(H.u(ctx), "forge_x3y0z2") or H.char_at_om_location(H.u(ctx), "forge_x0y1z2") or H.char_at_om_location(H.u(ctx), "forge_x1y1z2") or H.char_at_om_location(H.u(ctx), "forge_x2y1z2") or H.char_at_om_location(H.u(ctx), "forge_x3y1z2") or H.char_at_om_location(H.u(ctx), "forge_x0y2z2") or H.char_at_om_location(H.u(ctx), "forge_x1y2z2") or H.char_at_om_location(H.u(ctx), "forge_x2y2z2") or H.char_at_om_location(H.u(ctx), "forge_x3y2z2") or H.char_at_om_location(H.u(ctx), "forge_x0y3z2") or H.char_at_om_location(H.u(ctx), "forge_x1y3z2") or H.char_at_om_location(H.u(ctx), "forge_x2y3z2") or H.char_at_om_location(H.u(ctx), "forge_x3y3z2") or H.char_at_om_location(H.u(ctx), "forge_x0y0z3") or H.char_at_om_location(H.u(ctx), "forge_x1y0z3") or H.char_at_om_location(H.u(ctx), "forge_x2y0z3") or H.char_at_om_location(H.u(ctx), "forge_x3y0z3") or H.char_at_om_location(H.u(ctx), "forge_x0y1z3") or H.char_at_om_location(H.u(ctx), "forge_x1y1z3") or H.char_at_om_location(H.u(ctx), "forge_x2y1z3") or H.char_at_om_location(H.u(ctx), "forge_x3y1z3") or H.char_at_om_location(H.u(ctx), "forge_x0y2z3") or H.char_at_om_location(H.u(ctx), "forge_x1y2z3") or H.char_at_om_location(H.u(ctx), "forge_x2y2z3") or H.char_at_om_location(H.u(ctx), "forge_x3y2z3") or H.char_at_om_location(H.u(ctx), "forge_x0y3z3") or H.char_at_om_location(H.u(ctx), "forge_x1y3z3") or H.char_at_om_location(H.u(ctx), "forge_x2y3z3") or H.char_at_om_location(H.u(ctx), "forge_x3y3z3") or H.char_at_om_location(H.u(ctx), "forge_x0y0z4") or H.char_at_om_location(H.u(ctx), "forge_x1y0z4") or H.char_at_om_location(H.u(ctx), "forge_x2y0z4") or H.char_at_om_location(H.u(ctx), "forge_x3y0z4") or H.char_at_om_location(H.u(ctx), "forge_x0y1z4") or H.char_at_om_location(H.u(ctx), "forge_x1y1z4") or H.char_at_om_location(H.u(ctx), "forge_x2y1z4") or H.char_at_om_location(H.u(ctx), "forge_x3y1z4") or H.char_at_om_location(H.u(ctx), "forge_x0y2z4") or H.char_at_om_location(H.u(ctx), "forge_x1y2z4") or H.char_at_om_location(H.u(ctx), "forge_x2y2z4") or H.char_at_om_location(H.u(ctx), "forge_x3y2z4") or H.char_at_om_location(H.u(ctx), "forge_x0y3z4") or H.char_at_om_location(H.u(ctx), "forge_x1y3z4") or H.char_at_om_location(H.u(ctx), "forge_x2y3z4") or H.char_at_om_location(H.u(ctx), "forge_x3y3z4")) == true
    end

    eoc_player_in_forge = function(ctx)
    if H.char_at_om_location(H.u(ctx), "forge_x0y0z0") or H.char_at_om_location(H.u(ctx), "forge_x1y0z0") or H.char_at_om_location(H.u(ctx), "forge_x2y0z0") or H.char_at_om_location(H.u(ctx), "forge_x3y0z0") or H.char_at_om_location(H.u(ctx), "forge_x0y1z0") or H.char_at_om_location(H.u(ctx), "forge_x1y1z0") or H.char_at_om_location(H.u(ctx), "forge_x2y1z0") or H.char_at_om_location(H.u(ctx), "forge_x3y1z0") or H.char_at_om_location(H.u(ctx), "forge_x0y2z0") or H.char_at_om_location(H.u(ctx), "forge_x1y2z0") or H.char_at_om_location(H.u(ctx), "forge_x2y2z0") or H.char_at_om_location(H.u(ctx), "forge_x3y2z0") or H.char_at_om_location(H.u(ctx), "forge_x0y3z0") or H.char_at_om_location(H.u(ctx), "forge_x1y3z0") or H.char_at_om_location(H.u(ctx), "forge_x2y3z0") or H.char_at_om_location(H.u(ctx), "forge_x3y3z0") or H.char_at_om_location(H.u(ctx), "forge_x0y0z1") or H.char_at_om_location(H.u(ctx), "forge_x1y0z1") or H.char_at_om_location(H.u(ctx), "forge_x2y0z1") or H.char_at_om_location(H.u(ctx), "forge_x3y0z1") or H.char_at_om_location(H.u(ctx), "forge_x0y1z1") or H.char_at_om_location(H.u(ctx), "forge_x1y1z1") or H.char_at_om_location(H.u(ctx), "forge_x2y1z1") or H.char_at_om_location(H.u(ctx), "forge_x3y1z1") or H.char_at_om_location(H.u(ctx), "forge_x0y2z1") or H.char_at_om_location(H.u(ctx), "forge_x1y2z1") or H.char_at_om_location(H.u(ctx), "forge_x2y2z1") or H.char_at_om_location(H.u(ctx), "forge_x3y2z1") or H.char_at_om_location(H.u(ctx), "forge_x0y3z1") or H.char_at_om_location(H.u(ctx), "forge_x1y3z1") or H.char_at_om_location(H.u(ctx), "forge_x2y3z1") or H.char_at_om_location(H.u(ctx), "forge_x3y3z1") or H.char_at_om_location(H.u(ctx), "forge_x0y0z2") or H.char_at_om_location(H.u(ctx), "forge_x1y0z2") or H.char_at_om_location(H.u(ctx), "forge_x2y0z2") or H.char_at_om_location(H.u(ctx), "forge_x3y0z2") or H.char_at_om_location(H.u(ctx), "forge_x0y1z2") or H.char_at_om_location(H.u(ctx), "forge_x1y1z2") or H.char_at_om_location(H.u(ctx), "forge_x2y1z2") or H.char_at_om_location(H.u(ctx), "forge_x3y1z2") or H.char_at_om_location(H.u(ctx), "forge_x0y2z2") or H.char_at_om_location(H.u(ctx), "forge_x1y2z2") or H.char_at_om_location(H.u(ctx), "forge_x2y2z2") or H.char_at_om_location(H.u(ctx), "forge_x3y2z2") or H.char_at_om_location(H.u(ctx), "forge_x0y3z2") or H.char_at_om_location(H.u(ctx), "forge_x1y3z2") or H.char_at_om_location(H.u(ctx), "forge_x2y3z2") or H.char_at_om_location(H.u(ctx), "forge_x3y3z2") or H.char_at_om_location(H.u(ctx), "forge_x0y0z3") or H.char_at_om_location(H.u(ctx), "forge_x1y0z3") or H.char_at_om_location(H.u(ctx), "forge_x2y0z3") or H.char_at_om_location(H.u(ctx), "forge_x3y0z3") or H.char_at_om_location(H.u(ctx), "forge_x0y1z3") or H.char_at_om_location(H.u(ctx), "forge_x1y1z3") or H.char_at_om_location(H.u(ctx), "forge_x2y1z3") or H.char_at_om_location(H.u(ctx), "forge_x3y1z3") or H.char_at_om_location(H.u(ctx), "forge_x0y2z3") or H.char_at_om_location(H.u(ctx), "forge_x1y2z3") or H.char_at_om_location(H.u(ctx), "forge_x2y2z3") or H.char_at_om_location(H.u(ctx), "forge_x3y2z3") or H.char_at_om_location(H.u(ctx), "forge_x0y3z3") or H.char_at_om_location(H.u(ctx), "forge_x1y3z3") or H.char_at_om_location(H.u(ctx), "forge_x2y3z3") or H.char_at_om_location(H.u(ctx), "forge_x3y3z3") or H.char_at_om_location(H.u(ctx), "forge_x0y0z4") or H.char_at_om_location(H.u(ctx), "forge_x1y0z4") or H.char_at_om_location(H.u(ctx), "forge_x2y0z4") or H.char_at_om_location(H.u(ctx), "forge_x3y0z4") or H.char_at_om_location(H.u(ctx), "forge_x0y1z4") or H.char_at_om_location(H.u(ctx), "forge_x1y1z4") or H.char_at_om_location(H.u(ctx), "forge_x2y1z4") or H.char_at_om_location(H.u(ctx), "forge_x3y1z4") or H.char_at_om_location(H.u(ctx), "forge_x0y2z4") or H.char_at_om_location(H.u(ctx), "forge_x1y2z4") or H.char_at_om_location(H.u(ctx), "forge_x2y2z4") or H.char_at_om_location(H.u(ctx), "forge_x3y2z4") or H.char_at_om_location(H.u(ctx), "forge_x0y3z4") or H.char_at_om_location(H.u(ctx), "forge_x1y3z4") or H.char_at_om_location(H.u(ctx), "forge_x2y3z4") or H.char_at_om_location(H.u(ctx), "forge_x3y3z4") then
        H.eoc_add_effect(H.u(ctx), "safe_shoppers", 3600, nil, 1, nil)
        return true
    end
    return false
    end
    EOC["EOC_PLAYER_IN_FORGE"] = eoc_player_in_forge

    EOC["EOC_SUMMON_MUSHROOMS"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "mag_summon_mushrooms", false, { min_level = 1 })
    return true
    end

    EOC["EOC_SUMMON_STAG_BEETLE"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "mag_call_stag_beetle_real", false, { targeted = true, min_level = 1 })
    services.messages.add(ctx:expand_text(services.translate("The stag beetle arrives, it is massive and powerful.  It can be used to carry you and your belongings so long as you have a wildwood rune and the skill to ride it.")), "good")
    return true
    end

    EOC["EOC_SUMMON_ZOMBIE"] = function(ctx)
    do
        local switch_val = H.char_spell_level(H.u(ctx), "summon_undead")
        if switch_val == 0 then
            H.eoc_cast_spell(H.u(ctx), "summon_zombie", false, nil)
        elseif switch_val == 7 then
            H.eoc_cast_spell(H.u(ctx), "summon_tough_zombie", false, nil)
        elseif switch_val == 14 then
            H.eoc_cast_spell(H.u(ctx), "summon_zombie_brute", false, nil)
        elseif switch_val == 21 then
            H.eoc_cast_spell(H.u(ctx), "summon_skeleton", false, nil)
        elseif switch_val == 28 then
            H.eoc_cast_spell(H.u(ctx), "summon_skeleton_brute", false, nil)
        elseif switch_val == 35 then
            H.eoc_cast_spell(H.u(ctx), "summon_skeleton_hulk", false, nil)
        end
    end
    return true
    end

    EOC["EOC_SUMMON_ZOMBIE_SWARM"] = function(ctx)
    do
        local switch_val = H.char_spell_level(H.u(ctx), "summon_undead_swarm")
        if switch_val == 0 then
            H.eoc_cast_spell(H.u(ctx), "summon_zombie_dog", false, nil)
        elseif switch_val == 5 then
            H.eoc_cast_spell(H.u(ctx), "summon_dog_skeleton", false, nil)
        elseif switch_val == 10 then
            H.eoc_cast_spell(H.u(ctx), "summon_zougar", false, nil)
        elseif switch_val == 15 then
            H.eoc_cast_spell(H.u(ctx), "summon_wolf_skeleton", false, nil)
        elseif switch_val == 20 then
            H.eoc_cast_spell(H.u(ctx), "summon_dog_zombie_brute", false, nil)
        elseif switch_val == 25 then
            H.eoc_cast_spell(H.u(ctx), "summon_dog_skeleton_brute", false, nil)
        elseif switch_val == 30 then
            H.eoc_cast_spell(H.u(ctx), "summon_dog_zombie_hulk", false, nil)
        elseif switch_val == 35 then
            H.eoc_cast_spell(H.u(ctx), "summon_zougar_hunter", false, nil)
        end
    end
    return true
    end

    EOC["EOC_TECHNOMANCER_POWER_LINKAGE_ITEM"] = function(ctx)
    H.set_item_flag(H.npc(ctx), "USE_UPS", true)
    return true
    end

    COND["EOC_VALIDATE_FORGE"] = function(ctx)
        return H.truthy((H.var_exists("global", nil, ctx, "loc_forge_of_wonders") and 1 or 0))
    end

    eoc_validate_forge = function(ctx)
    if H.truthy((H.var_exists("global", nil, ctx, "loc_forge_of_wonders") and 1 or 0)) then
        return true
    else
        ccb.presentation.notice(ctx:expand_text(services.translate("MANUALLY FINDING THE FORGE AS A FALLBACK (PRESS SPACE).")))
        H.eoc_loc_var(H.u(ctx), ctx, "global", "loc_forge_of_wonders", { terrain = "forge_x2y2z1" }, { z = 0 }, { kind = "furniture", id = H.safe_id("furniture", "f_magiclysm_greater_translocator_gate") }, { target_max_radius = 26 }, nil, false, true, {  }, {  })
        return false
    end
    end
    EOC["EOC_VALIDATE_FORGE"] = eoc_validate_forge

    COND["EOC_WARG_FOOD_ISNT_REAL"] = function(ctx)
        return (not (H.char_has_trait(H.u(ctx), "THRESH_SPECIES_GOBLIN") == 1)) and H.char_has_item(H.u(ctx), "warg_food")
    end

    EOC["EOC_WARG_FOOD_ISNT_REAL"] = function(ctx)
    if (not (H.char_has_trait(H.u(ctx), "THRESH_SPECIES_GOBLIN") == 1)) and H.char_has_item(H.u(ctx), "warg_food") then
        H.remove_item(H.u(ctx), "warg_food")
        H.remove_item(H.npc(ctx), "warg_food")
        H.eoc_spawn_item(H.u(ctx), "meat", 1, false, false, nil)
        return true
    end
    return false
    end

    COND["EOC_DUST_REBORN"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "DUST_REBORN") == 1
    end

    EOC["EOC_DUST_REBORN"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "DUST_REBORN") == 1 then
        H.eoc_add_effect(H.u(ctx), "incorporeal", 1, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "downed", 1, nil, nil, nil)
        H.set_char_hp(H.u(ctx), "ALL", 999, "=")
        H.adjust_calories(H.u(ctx), 70000, "=", false)
        H.eoc_spawn_item(H.u(ctx), "corpse_painful", 1, false, false, nil)
        H.schedule_eoc(1, "eoc:EOC_DUST_REBORN_2")
        services.messages.add(ctx:expand_text(services.translate("You feel an insane pain, as your soul is pulled off, out of your body.  Second later, your mind were pulled somewhere else, in the place you visit before.")), "neutral")
        return true
    end
    return false
    end

    eoc_iron_allergy_wearing_iron_followup = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { worn_only = true }, { wielded_only = true } }, { "EOC_IRON_ALLERGY_WEARING_IRON_RESULT_TRUE" }, { "EOC_IRON_ALLERGY_WEARING_IRON_RESULT_FALSE" })
    return true
    end
    EOC["EOC_IRON_ALLERGY_WEARING_IRON_FOLLOWUP"] = eoc_iron_allergy_wearing_iron_followup

    eoc_iron_allergy_wearing_steel_followup = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { worn_only = true }, { worn_only = true }, { worn_only = true }, { worn_only = true }, { worn_only = true }, { worn_only = true }, { worn_only = true }, { worn_only = true }, { worn_only = true }, { worn_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { worn_only = true }, { wielded_only = true }, { wielded_only = true } }, { "EOC_IRON_ALLERGY_WEARING_STEEL_RESULT_TRUE" }, { "EOC_IRON_ALLERGY_WEARING_STEEL_RESULT_FALSE" })
    return true
    end
    EOC["EOC_IRON_ALLERGY_WEARING_STEEL_FOLLOWUP"] = eoc_iron_allergy_wearing_steel_followup

    COND["EOC_LOVES_SHINY_OBJECTS_UNWEARING"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "LOVES_SHINY_OBJECTS") == 1
    end

    EOC["EOC_LOVES_SHINY_OBJECTS_UNWEARING"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "LOVES_SHINY_OBJECTS") == 1 then
        H.schedule_eoc(1, "eoc:EOC_LOVES_SHINY_OBJECTS_FOLLOWUP")
        return true
    end
    return false
    end

    COND["EOC_LOVES_SHINY_OBJECTS_WEARING"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "LOVES_SHINY_OBJECTS") == 1
    end

    EOC["EOC_LOVES_SHINY_OBJECTS_WEARING"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "LOVES_SHINY_OBJECTS") == 1 then
        eoc_loves_shiny_objects_followup(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_LOVES_SHINY_OBJECTS_WIELDING"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "LOVES_SHINY_OBJECTS") == 1
    end

    EOC["EOC_LOVES_SHINY_OBJECTS_WIELDING"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "LOVES_SHINY_OBJECTS") == 1 then
        eoc_loves_shiny_objects_followup(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    EOC["EOC_MAGICLYSM_WEARING_RING_OF_SUSTENANCE_FOLLOW_UP"] = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { id = "mring_sustenance", worn_only = true } }, { "EOC_MAGICLYSM_WEARING_RING_OF_SUSTENANCE_FOLLOW_UP_TRUE" }, { "EOC_MAGICLYSM_WEARING_RING_OF_SUSTENANCE_FOLLOW_UP_FALSE" })
    return true
    end

    EOC["EOC_FORGE_GAME_LOAD"] = function(ctx)
    eoc_player_in_forge(H.sub_ctx(ctx))
    return true
    end

    EOC["EOC_CALL_STAG_BEETLE"] = function(ctx)
    H.grant_mutation(H.u(ctx), "MAG_STAG_BEETLE_BOND")
    H.activate_mutation(H.u(ctx), "MAG_STAG_BEETLE_BOND")
    services.messages.add(ctx:expand_text(services.translate("The wildwood beetle makes its call.  You feel something large coming, and it is coming fast.")), "good")
    H.schedule_eoc(H.rand_int(5, 50), "eoc:EOC_SUMMON_STAG_BEETLE")
    H.schedule_eoc(28800, "eoc:EOC_LOSE_STAG_BEETLE_BOND")
    H.schedule_eoc(H.rand_int(25, 50), "eoc:EOC_SUMMON_MUSHROOMS")
    services.messages.add(ctx:expand_text(services.translate("The wildwood beetle makes its call, but only some small beetles respond.  They'll bring you a small gift.")), "good")
    return true
    end

    COND["EOC_FORGE_TELEPORT"] = function(ctx)
        return (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false) and (not ((H.char_has_trait(H.u(ctx), "MUTE") == 1) or (H.char_has_trait(H.u(ctx), "ILLITERATE") == 1)))
    end

    EOC["EOC_FORGE_TELEPORT"] = function(ctx)
    if (((H.char_snap(H.u(ctx)) or {}).senses or {}).can_see ~= false) and (not ((H.char_has_trait(H.u(ctx), "MUTE") == 1) or (H.char_has_trait(H.u(ctx), "ILLITERATE") == 1))) then
        eoc_validate_forge(H.sub_ctx(ctx))
        H.consume_item(H.u(ctx), "forge_warp_scroll", 1, 0)
        H.eoc_spawn_item(H.u(ctx), "forge_return_warp_scroll", 1, false, false, nil)
        H.eoc_loc_var(H.u(ctx), ctx, "actor", "forge_return_point", nil, nil, nil, { min_radius = 0, max_radius = 0 }, nil, false, true, {  }, {  })
        H.teleport_to_var(ctx, "global", nil, "loc_forge_of_wonders")
        services.messages.add(ctx:expand_text(services.translate("As you recite the incantation the runes on the scroll begin to shift.  And in the blink of an eye you are suddenly somewhere else.")), "good")
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You need to be able to see, read, and speak to recite the incantation.")), "neutral")
        return false
    end
    end

    COND["EOC_IRON_ALLERGY_UNWEARING_IRON_OR_STEEL"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "IRON_ALLERGY") == 1
    end

    EOC["EOC_IRON_ALLERGY_UNWEARING_IRON_OR_STEEL"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "IRON_ALLERGY") == 1 then
        H.schedule_eoc(1, "eoc:EOC_IRON_ALLERGY_WEARING_IRON_FOLLOWUP")
        H.schedule_eoc(1, "eoc:EOC_IRON_ALLERGY_WEARING_STEEL_FOLLOWUP")
        return true
    end
    return false
    end

    COND["EOC_IRON_ALLERGY_WEARING_IRON_OR_STEEL"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "IRON_ALLERGY") == 1
    end

    EOC["EOC_IRON_ALLERGY_WEARING_IRON_OR_STEEL"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "IRON_ALLERGY") == 1 then
        eoc_iron_allergy_wearing_iron_followup(H.sub_ctx(ctx))
        eoc_iron_allergy_wearing_steel_followup(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_IRON_ALLERGY_WIELDING_IRON_OR_STEEL"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "IRON_ALLERGY") == 1
    end

    EOC["EOC_IRON_ALLERGY_WIELDING_IRON_OR_STEEL"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "IRON_ALLERGY") == 1 then
        eoc_iron_allergy_wearing_iron_followup(H.sub_ctx(ctx))
        eoc_iron_allergy_wearing_steel_followup(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_MAGICLYSM_WEARING_RING_OF_SUSTENANCE"] = function(ctx)
        return ("mring_sustenance" == (H.var_str("context", nil, ctx, "itype", "")))
    end

    EOC["EOC_MAGICLYSM_WEARING_RING_OF_SUSTENANCE"] = function(ctx)
    if "mring_sustenance" == (H.var_str("context", nil, ctx, "itype", "")) then
        H.eoc_add_effect(H.u(ctx), "effect_mring_sustenance", -1, nil, nil, nil)
        H.schedule_eoc(60, "eoc:EOC_MAGICLYSM_WEARING_RING_OF_SUSTENANCE_FOLLOW_UP")
        return true
    end
    return false
    end

    COND["EOC_MAGICLYSM_WEARING_RING_OF_SUSTENANCE_FOLLOW_UP_TRUE"] = function(ctx)
        return H.creature_effect_intensity(H.u(ctx), "effect_mring_sustenance") >= 25
    end

    EOC["EOC_MAGICLYSM_WEARING_RING_OF_SUSTENANCE_FOLLOW_UP_TRUE"] = function(ctx)
    if H.creature_effect_intensity(H.u(ctx), "effect_mring_sustenance") >= 25 then
        if (((H.char_snap(H.u(ctx)) or {}).needs or {}).kcal_percent or 0) <= 60 then
            H.adjust_calories(H.u(ctx), 5, "+=", false)
        end
        if (((H.char_snap(H.u(ctx)) or {}).needs or {}).kcal_percent or 0) <= 94.4 then
            H.adjust_calories(H.u(ctx), 7, "+=", false)
        end
        H.schedule_eoc(60, "eoc:EOC_MAGICLYSM_WEARING_RING_OF_SUSTENANCE_FOLLOW_UP")
        return true
    else
        H.schedule_eoc(60, "eoc:EOC_MAGICLYSM_WEARING_RING_OF_SUSTENANCE_FOLLOW_UP")
        return false
    end
    end

    EOC["EOC_STAG_BEETLE_SELECTOR"] = function(ctx)
    do
        local _choices, _targets = {}, {}
        H.add_eoc_choice(ctx, _choices, _targets, { index = 1, eoc = "EOC_CALL_STAG_BEETLE", label = ctx:expand_text(services.translate("Call stag beetle for riding")), description = ctx:expand_text(services.translate("Call a stag beetle for riding.  Will respond if you haven't called for one in awhile.")), hotkey = "1", show_disabled = true })
        H.add_eoc_choice(ctx, _choices, _targets, { index = 2, eoc = "EOC_CALL_FORAGING_BEETLES", label = ctx:expand_text(services.translate("Call beetles for foraging")), description = ctx:expand_text(services.translate("Call local beetles to forage hidden areas around you.")), hotkey = "2", show_disabled = true })
        if #_choices > 0 then
            local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = false })
            if _res and _res.accepted and _res.id and _targets[_res.id] then
                H.run_eoc(_targets[_res.id], ctx)
            end
        end
    end
    return true
    end

    COND["EOC_CONJURE_UPS_EFFECT"] = function(ctx)
        return H.var_num(H.u(ctx), "technomancer_conjure_ups_powering") >= 1
    end

    eoc_conjure_ups_effect = function(ctx)
    if H.var_num(H.u(ctx), "technomancer_conjure_ups_powering") >= 1 then
        H.set_var("actor", H.u(ctx), ctx, "technomancer_conjure_ups_item_count", 0)
        eoc_conjure_ups_effect_get_item_count(H.sub_ctx(ctx))
        eoc_conjure_ups_effect_ammend_item_count(H.sub_ctx(ctx))
        H.set_var("actor", H.u(ctx), ctx, "technomancer_conjure_ups_max_indv_power", math.floor((H.var_num(H.u(ctx), "technomancer_conjure_ups_powering") / H.var_num(H.u(ctx), "technomancer_conjure_ups_item_count"))))
        eoc_conjure_ups_effect_power_items(H.sub_ctx(ctx))
        return true
    end
    return false
    end
    EOC["EOC_CONJURE_UPS_EFFECT"] = eoc_conjure_ups_effect

    COND["EOC_CONJURE_UPS_EFFECT_BEGIN"] = function(ctx)
        return H.char_has_item(H.u(ctx), "technomancer_summoned_ups")
    end

    eoc_conjure_ups_effect_begin = function(ctx)
    if H.char_has_item(H.u(ctx), "technomancer_summoned_ups") then
        H.schedule_eoc(60, "eoc:EOC_CONJURE_UPS_EFFECT_BEGIN")
        H.set_var("actor", H.u(ctx), ctx, "technomancer_conjure_ups_powering", ((H.char_spell_level(H.u(ctx), "technomancer_conjure_ups") / 3) + 1))
        eoc_conjure_ups_effect(H.sub_ctx(ctx))
        return true
    end
    return false
    end
    EOC["EOC_CONJURE_UPS_EFFECT_BEGIN"] = eoc_conjure_ups_effect_begin

    COND["EOC_CONJURE_UPS_EFFECT_POWER_ITEMS"] = function(ctx)
        return (H.var_num(H.u(ctx), "technomancer_conjure_ups_powering") >= 1) and (H.var_num(H.u(ctx), "technomancer_conjure_ups_item_count") >= 1)
    end

    eoc_conjure_ups_effect_power_items = function(ctx)
    if (H.var_num(H.u(ctx), "technomancer_conjure_ups_powering") >= 1) and (H.var_num(H.u(ctx), "technomancer_conjure_ups_item_count") >= 1) then
        H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { {  } }, { "EOC_CONJURE_UPS_EFFECT_POWER_ITEMS_DISTRIBUTION" }, {  })
        eoc_conjure_ups_effect(H.sub_ctx(ctx))
        return true
    end
    return false
    end
    EOC["EOC_CONJURE_UPS_EFFECT_POWER_ITEMS"] = eoc_conjure_ups_effect_power_items

    EOC["EOC_CONJURE_UPS_INITIATE"] = function(ctx)
    H.schedule_eoc(math.floor((((H.char_spell_level(H.u(ctx), "technomancer_conjure_ups") * 100) + 1000) * H._jm_summoning_proficiency_modifier(ctx))), "eoc:EOC_CONJURE_UPS_REMOVER")
    H.eoc_spawn_item(H.u(ctx), "technomancer_summoned_ups", 1, false, false, nil)
    eoc_conjure_ups_effect_begin(H.sub_ctx(ctx))
    return true
    end

end
