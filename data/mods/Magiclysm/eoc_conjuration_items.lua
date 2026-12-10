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
    do local _g = H.safe_id('json_flag', "FILTHY"); if H.npc(ctx) and _g then services.items.set_flag(H.npc(ctx), _g, false) end end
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
    do local g = H.safe_id('item', "technomancer_summoned_ups"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
    do local g = H.safe_id('item', "technomancer_summoned_ups_2"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
    do local g = H.safe_id('item', "technomancer_summoned_ups_3"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
    do local g = H.safe_id('item', "technomancer_summoned_ups_4"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
    do local g = H.safe_id('item', "technomancer_summoned_ups_5"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
    do local g = H.safe_id('item', "technomancer_summoned_ups_6"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
    return true
    end

    COND["EOC_DISJUNCTION_REMOVE_ITEMS"] = function(ctx)
        return ("effect_disjunction" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["EOC_DISJUNCTION_REMOVE_ITEMS"] = function(ctx)
    if "effect_disjunction" == (H.var_str("context", nil, ctx, "effect", "")) then
        do local g = H.safe_id('item', "decaying_boneclub"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "tentacle_whip"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "fleshpouch"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "aura_caustic"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "item_biomancer_scalpel_fingers"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        H.lose_trait(H.u(ctx), "BIO_LASHING_TENTACLES")
        H.lose_trait(H.u(ctx), "BIOMANCER_EAT_TONS_OF_FOOD_01")
        H.lose_trait(H.u(ctx), "BIOMANCER_EAT_TONS_OF_FOOD_02")
        H.lose_trait(H.u(ctx), "BIOMANCER_EAT_TONS_OF_FOOD_03")
        H.lose_trait(H.u(ctx), "BIOMANCER_EAT_TONS_OF_FOOD_04")
        H.lose_trait(H.u(ctx), "BIOMANCER_EAT_TONS_OF_FOOD_05")
        do local g = H.safe_id('item', "druid_recurve"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "druid_naturearrows1"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "druid_quiver"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "druid_quiver_plus"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "aura_feral"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "aura_feral_plus"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "druid_bandages"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "arrow_druid"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "aura_bearmantle"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "druid_bramble_spear_item"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "aura_druid_breathing_water"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "aura_druid_waterwalk"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "stonefist"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "aura_stoneskin"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "eshaper_hammer"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "eshaper_pickaxe"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "eshaper_ax"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "eshaper_knife"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "eshaper_shovel"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "finger_firelighter"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "ice_gliders"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "item_kelvinist_frozen_heart"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "shield_ice"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "armor_frost"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "flamesword"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "jar_3l_force"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "impactsling"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "stormhammer"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "stormglove"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "electric_lighter"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "flask_ethereal_rebreather"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "item_armor_magus_mage_conjured_armor"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "magic_lamp"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "technomancer_summoned_radio"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "technomancer_welder"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "technomancer_far_sight_lens"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "druid_thorn_skin_item"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "bonespear"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "longsword_holy"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "technomancer_summoned_ups"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "alchemist_bomb"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "alchemist_mine"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "artificer_toolkit"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "demon_possession_aura"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "aura_auroral_guard"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "holy_shield"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "longsword_judgement"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "flarewhip"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "force_magical_armor"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "subzero_talons"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "aura_cold_energy"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "pocket_sun"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "thought_shield_item"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "thought_shield_plus_item"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        return true
    end
    return false
    end

    COND["EOC_DISPEL_MAGIC_REMOVE_ITEMS"] = function(ctx)
        return ("effect_dispel_magic" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["EOC_DISPEL_MAGIC_REMOVE_ITEMS"] = function(ctx)
    if "effect_dispel_magic" == (H.var_str("context", nil, ctx, "effect", "")) then
        do local g = H.safe_id('item', "decaying_boneclub"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "tentacle_whip"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "fleshpouch"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "aura_caustic"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "item_biomancer_scalpel_fingers"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        H.lose_trait(H.u(ctx), "BIO_LASHING_TENTACLES")
        H.lose_trait(H.u(ctx), "BIOMANCER_EAT_TONS_OF_FOOD_01")
        H.lose_trait(H.u(ctx), "BIOMANCER_EAT_TONS_OF_FOOD_02")
        H.lose_trait(H.u(ctx), "BIOMANCER_EAT_TONS_OF_FOOD_03")
        H.lose_trait(H.u(ctx), "BIOMANCER_EAT_TONS_OF_FOOD_04")
        H.lose_trait(H.u(ctx), "BIOMANCER_EAT_TONS_OF_FOOD_05")
        do local g = H.safe_id('item', "druid_recurve"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "druid_naturearrows1"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "druid_quiver"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "druid_quiver_plus"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "aura_feral"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "aura_feral_plus"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "druid_bandages"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "arrow_druid"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "aura_bearmantle"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "druid_bramble_spear_item"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "aura_druid_breathing_water"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "aura_druid_waterwalk"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "stonefist"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "aura_stoneskin"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "eshaper_hammer"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "eshaper_pickaxe"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "eshaper_ax"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "eshaper_knife"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "eshaper_shovel"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "finger_firelighter"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "ice_gliders"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "shield_ice"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "armor_frost"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "flamesword"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "jar_3l_force"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "impactsling"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "stormhammer"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "stormglove"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "electric_lighter"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "flask_ethereal_rebreather"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "item_armor_magus_mage_conjured_armor"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "item_armor_magus_mage_conjured_armor"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "magic_lamp"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "technomancer_summoned_radio"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "technomancer_welder"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "technomancer_far_sight_lens"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "thought_shield_item"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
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
        do local _a, _v = H.u(ctx), "bad_food"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "blood"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "calcium"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "instability"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "iron"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen_alpha"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen_batrachian"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen_beast"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen_bird"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen_cattle"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen_cephalopod"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen_chelator"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen_chimera"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen_elfa"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen_feline"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen_fish"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen_gastropod"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen_human"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen_insect"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen_lizard"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen_lupine"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen_medical"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen_mouse"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen_plant"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen_rabbit"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen_raptor"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen_rat"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen_slime"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen_spider"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen_troglobite"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen_ursine"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagenic_slurry"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutant_toxin"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "redcells"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "vitC"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 0; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        return true
    end
    return false
    end

    COND["EOC_FORGE_LOCKDOWN"] = function(ctx)
        return not (H.char_has_trait(H.u(ctx), "VAULT_DEFENDER") == 1)
    end

    EOC["EOC_FORGE_LOCKDOWN"] = function(ctx)
    if not (H.char_has_trait(H.u(ctx), "VAULT_DEFENDER") == 1) then
        do local _g = H.safe_id('mutation', "MARK_FOR_DEATH_VALZAIN"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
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
    do local _eg = H.safe_id('effect', "effect_iron_allergy_wearing_iron"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    return true
    end

    EOC["EOC_IRON_ALLERGY_WEARING_IRON_RESULT_TRUE"] = function(ctx)
    H.eoc_add_effect(H.u(ctx), "effect_iron_allergy_wearing_iron", -1, nil, nil, nil)
    return true
    end

    EOC["EOC_IRON_ALLERGY_WEARING_STEEL_RESULT_FALSE"] = function(ctx)
    do local _eg = H.safe_id('effect', "effect_iron_allergy_wearing_steel"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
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
    do local _g = H.safe_id('morale', "morale_need_shiny_objects"); if H.u(ctx) and _g then services.morale.remove(H.u(ctx), _g) end end
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { worn_only = true }, { worn_only = true } }, { "EOC_LOVES_SHINY_OBJECTS_FOLLOWUP_TRUE" }, {  })
    services.messages.add(ctx:expand_text(services.translate("You have <u_val:shiny_count> shiny objects.")), "debug")
    if H.var_num(H.u(ctx), "shiny_count") < 6 then
        do local _g = H.safe_id('morale', "morale_need_shiny_objects"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, math.floor(((-30) + (H.var_num(H.u(ctx), "shiny_count") * 5))), math.floor(((-30) + (H.var_num(H.u(ctx), "shiny_count") * 5))), { duration = services.time.duration_from_turns(604800), decay_start = services.time.duration(30, 'minutes') }) end end
    end
    return true
    end
    EOC["EOC_LOVES_SHINY_OBJECTS_FOLLOWUP"] = eoc_loves_shiny_objects_followup

    EOC["EOC_MAGICLYSM_WEARING_RING_OF_SUSTENANCE_FOLLOW_UP_FALSE"] = function(ctx)
    do local _eg = H.safe_id('effect', "effect_mring_sustenance"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    return true
    end

    EOC["EOC_MAGUS_DIAMOND_IMBUEMENT_ITEM"] = function(ctx)
    do local _g = H.safe_id('json_flag', "DIAMOND"); if H.npc(ctx) and _g then services.items.set_flag(H.npc(ctx), _g, true) end end
    do local _g = H.safe_id('json_flag', "DURABLE_MELEE"); if H.npc(ctx) and _g then services.items.set_flag(H.npc(ctx), _g, true) end end
    do local _g = H.safe_id('json_flag', "NO_REPAIR"); if H.npc(ctx) and _g then services.items.set_flag(H.npc(ctx), _g, true) end end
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
    do local _g = H.safe_id('json_flag', "USE_UPS"); if H.npc(ctx) and _g then services.items.set_flag(H.npc(ctx), _g, true) end end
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
        do local g = H.safe_id('item', "warg_food"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        do local g = H.safe_id('item', "warg_food"); if g and H.npc(ctx) then services.inventory.remove_type(H.npc(ctx), g) end end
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
        do local _a = H.u(ctx); if _a then if "=" == '=' then services.needs.set_calories(_a, math.floor(70000 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 70000; local _d = ("=" == '+=') and _nxt or (("=" == '-=') and -_nxt or (("=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), false) end end end
        H.eoc_spawn_item(H.u(ctx), "corpse_painful", 1, false, false, nil)
        do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_DUST_REBORN_2", nil) end end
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
        do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_LOVES_SHINY_OBJECTS_FOLLOWUP", nil) end end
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
    do local _g = H.safe_id('mutation', "MAG_STAG_BEETLE_BOND"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
    do local _g = H.safe_id('mutation', "MAG_STAG_BEETLE_BOND"); if H.u(ctx) and _g then services.mutations.invoke_activation(H.u(ctx), _g, true) end end
    services.messages.add(ctx:expand_text(services.translate("The wildwood beetle makes its call.  You feel something large coming, and it is coming fast.")), "good")
    do local _t = math.max(1, H.rand_int(5, 50)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_SUMMON_STAG_BEETLE", nil) end end
    do local _t = math.max(1, 28800); if services.characters then ccb.tasks.after(_t, "eoc:EOC_LOSE_STAG_BEETLE_BOND", nil) end end
    do local _t = math.max(1, H.rand_int(25, 50)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_SUMMON_MUSHROOMS", nil) end end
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
        do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_IRON_ALLERGY_WEARING_IRON_FOLLOWUP", nil) end end
        do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_IRON_ALLERGY_WEARING_STEEL_FOLLOWUP", nil) end end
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
        do local _t = math.max(1, 60); if services.characters then ccb.tasks.after(_t, "eoc:EOC_MAGICLYSM_WEARING_RING_OF_SUSTENANCE_FOLLOW_UP", nil) end end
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
            do local _a = H.u(ctx); if _a then if "+=" == '=' then services.needs.set_calories(_a, math.floor(5 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 5; local _d = ("+=" == '+=') and _nxt or (("+=" == '-=') and -_nxt or (("+=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), false) end end end
        end
        if (((H.char_snap(H.u(ctx)) or {}).needs or {}).kcal_percent or 0) <= 94.4 then
            do local _a = H.u(ctx); if _a then if "+=" == '=' then services.needs.set_calories(_a, math.floor(7 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 7; local _d = ("+=" == '+=') and _nxt or (("+=" == '-=') and -_nxt or (("+=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), false) end end end
        end
        do local _t = math.max(1, 60); if services.characters then ccb.tasks.after(_t, "eoc:EOC_MAGICLYSM_WEARING_RING_OF_SUSTENANCE_FOLLOW_UP", nil) end end
        return true
    else
        do local _t = math.max(1, 60); if services.characters then ccb.tasks.after(_t, "eoc:EOC_MAGICLYSM_WEARING_RING_OF_SUSTENANCE_FOLLOW_UP", nil) end end
        return false
    end
    end

    EOC["EOC_STAG_BEETLE_SELECTOR"] = function(ctx)
    do
        local _choices, _targets = {}, {}
        do local _en = (E.cond["EOC_CALL_STAG_BEETLE"] == nil or E.cond["EOC_CALL_STAG_BEETLE"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Call stag beetle for riding")), description = ctx:expand_text(services.translate("Call a stag beetle for riding.  Will respond if you haven't called for one in awhile.")), enabled = _en, hotkey = "1" }); _targets[tostring(1)] = "EOC_CALL_STAG_BEETLE" end end
        do local _en = (E.cond["EOC_CALL_FORAGING_BEETLES"] == nil or E.cond["EOC_CALL_FORAGING_BEETLES"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Call beetles for foraging")), description = ctx:expand_text(services.translate("Call local beetles to forage hidden areas around you.")), enabled = _en, hotkey = "2" }); _targets[tostring(2)] = "EOC_CALL_FORAGING_BEETLES" end end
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
        do local _t = math.max(1, 60); if services.characters then ccb.tasks.after(_t, "eoc:EOC_CONJURE_UPS_EFFECT_BEGIN", nil) end end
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
    do local _t = math.max(1, math.floor((((H.char_spell_level(H.u(ctx), "technomancer_conjure_ups") * 100) + 1000) * H._jm_summoning_proficiency_modifier(ctx)))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_CONJURE_UPS_REMOVER", nil) end end
    H.eoc_spawn_item(H.u(ctx), "technomancer_summoned_ups", 1, false, false, nil)
    eoc_conjure_ups_effect_begin(H.sub_ctx(ctx))
    return true
    end

end
