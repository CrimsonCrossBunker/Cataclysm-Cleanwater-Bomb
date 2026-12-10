-- Domain EOC handlers: Magiclysm / eoc_arcane_schools
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_spell_grant_mana_add1_part2
    local eoc_spell_grant_mana_add2_part2
    local eoc_spell_grant_mana_mult1_part2
    local eoc_spell_grant_mana_mult2_part2
    local eoc_spell_grant_mana_regen1_part2
    local eoc_spell_grant_mana_regen2_part2
    local eoc_cleansing_flame_fire_foosteps_3

    COND["EOC_ATTUNEMENT_ARTIFICER_BATTERY_RECHARGING"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "ARTIFICER") == 1
    end

    EOC["EOC_ATTUNEMENT_ARTIFICER_BATTERY_RECHARGING"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "ARTIFICER") == 1 then
        H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { {  }, {  }, {  }, {  } }, { "EOC_ATTUNEMENT_ARTIFICER_BATTERY_RECHARGING_CHARGER" }, {  })
        return true
    end
    return false
    end

    COND["EOC_ATTUNEMENT_ARTIFICER_BATTERY_RECHARGING_CHARGER"] = function(ctx)
        return H.char_bionic_power(H.npc(ctx), "power") < H.char_bionic_power(H.npc(ctx), "power_max")
    end

    EOC["EOC_ATTUNEMENT_ARTIFICER_BATTERY_RECHARGING_CHARGER"] = function(ctx)
    if H.char_bionic_power(H.npc(ctx), "power") < H.char_bionic_power(H.npc(ctx), "power_max") then
        H.set_bionic_power(H.npc(ctx), (H.char_spell_level(H.u(ctx), "spy_wasp") + H.char_spell_level(H.u(ctx), "artificer_toolkit")), "+=")
        return true
    end
    return false
    end

    EOC["EOC_CLEANSING_FLAME_FIRE_FOOSTEPS_CLEANUP"] = function(ctx)
    do local _eg = H.safe_id('effect', "effect_flame_immunity"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    return true
    end

    EOC["EOC_FERAL_DABBLE_SPELLS_SELECTOR_SPELL"] = function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "feral_dabbler_chosen_spell_number", (services.random.native_int(0, H.round_half_away(99)) + 1))
    return true
    end

    COND["EOC_FERAL_MAGUS_PUSH_NEARBY_ENEMIES_BACK"] = function(ctx)
        return (ctx:has_speaker()) == true
    end

    EOC["EOC_FERAL_MAGUS_PUSH_NEARBY_ENEMIES_BACK"] = function(ctx)
    if ctx:has_speaker() then
        H.eoc_loc_var(H.npc(ctx), ctx, "context", "player_position", nil, nil, nil, nil, nil, false, true, {  }, {  })
        H.set_var("context", nil, ctx, "push_nearby_enemies_power_level", 8)
        H.set_var("context", nil, ctx, "telekinesis_weight_ratio", 55)
        H.set_var("context", nil, ctx, "weight_ratio", ((((ctx:get_number("push_nearby_enemies_power_level") or 0) * (ctx:get_number("telekinesis_weight_ratio") or 0)) + ((ctx:get_number("telekinesis_weight_ratio") or 0) / 2)) / (H.creature_weight(H.u(ctx)) / 1000000)))
        H.set_var("context", nil, ctx, "telekinesis_shove_spell_level", H.clamp_num((((ctx:get_number("weight_ratio") or 0) - 1) * 1.5), 0, 20))
        if services.random.native_probability(((ctx:get_number("weight_ratio") or 0) * 1000), (1000)) then
            H.eoc_add_effect(H.u(ctx), "downed", 2, nil, nil, nil)
        end
        if H.u(ctx) then services.characters.knockback(H.u(ctx), { force = math.floor((ctx:get_number("telekinesis_shove_spell_level") or 0)), stun = 2, dam_mult = math.floor((1 + ((ctx:get_number("telekinesis_shove_spell_level") or 0) * 0.4))), direction = H.get_tripoint_var("context", nil, ctx, "player_position") }) end
        return true
    end
    return false
    end

    COND["EOC_GIVE_CLAIRVOYANCE_OFF"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "RADIATION_MAGE") == 1) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "attunement_attunement_u_got_radiation_mage_attunement", ""))))
    end

    EOC["EOC_GIVE_CLAIRVOYANCE_OFF"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "RADIATION_MAGE") == 1) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "attunement_attunement_u_got_radiation_mage_attunement", "")))) then
        do local _g = H.safe_id('mutation', "CLAIRVOYANCE_OFF"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        H.set_var("actor", H.u(ctx), ctx, "attunement_attunement_u_got_radiation_mage_attunement", "yes")
        return true
    end
    return false
    end

    COND["EOC_GIVE_FREEZING_AURA_OFF"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "TUNDRA_MAGE") == 1) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "attunement_attunement_u_got_tundra_mage_attunement", ""))))
    end

    EOC["EOC_GIVE_FREEZING_AURA_OFF"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "TUNDRA_MAGE") == 1) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "attunement_attunement_u_got_tundra_mage_attunement", "")))) then
        do local _g = H.safe_id('mutation', "FREEZING_AURA_OFF"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        H.set_var("actor", H.u(ctx), ctx, "attunement_attunement_u_got_tundra_mage_attunement", "yes")
        return true
    end
    return false
    end

    COND["EOC_GIVE_FROZEN_PRESSURE_OFF"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "GLACIER_MAGE") == 1) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "attunement_attunement_u_got_glacier_mage_attunement", ""))))
    end

    EOC["EOC_GIVE_FROZEN_PRESSURE_OFF"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "GLACIER_MAGE") == 1) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "attunement_attunement_u_got_glacier_mage_attunement", "")))) then
        do local _g = H.safe_id('mutation', "FROZEN_PRESSURE_OFF"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        H.set_var("actor", H.u(ctx), ctx, "attunement_attunement_u_got_glacier_mage_attunement", "yes")
        return true
    end
    return false
    end

    COND["EOC_GIVE_MIND_READ"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "SHAMAN") == 1) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "attunement_attunement_u_got_shaman_attunement", ""))))
    end

    EOC["EOC_GIVE_MIND_READ"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "SHAMAN") == 1) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "attunement_attunement_u_got_shaman_attunement", "")))) then
        do local _g = H.safe_id('mutation', "MIND_READ_OFF"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        H.set_var("actor", H.u(ctx), ctx, "attunement_attunement_u_got_shaman_attunement", "yes")
        return true
    end
    return false
    end

    COND["EOC_GIVE_SOUL_PRESSURE_OFF"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "SOULFIRE") == 1) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "attunement_attunement_u_got_soulfire_attunement", ""))))
    end

    EOC["EOC_GIVE_SOUL_PRESSURE_OFF"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "SOULFIRE") == 1) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "attunement_attunement_u_got_soulfire_attunement", "")))) then
        do local _g = H.safe_id('mutation', "SOUL_PRESSURE_OFF"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        H.set_var("actor", H.u(ctx), ctx, "attunement_attunement_u_got_soulfire_attunement", "yes")
        return true
    end
    return false
    end

    COND["EOC_GIVE_TOXIC_AURA_OFF"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "WITHER_MAGE") == 1) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "attunement_attunement_u_got_wither_mage_attunement", ""))))
    end

    EOC["EOC_GIVE_TOXIC_AURA_OFF"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "WITHER_MAGE") == 1) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "attunement_attunement_u_got_wither_mage_attunement", "")))) then
        do local _g = H.safe_id('mutation', "TOXIC_AURA_OFF"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        H.set_var("actor", H.u(ctx), ctx, "attunement_attunement_u_got_wither_mage_attunement", "yes")
        return true
    end
    return false
    end

    COND["EOC_GRABBED_ARMS_MAKES_SOMATIC_SPELLS_HARDER"] = function(ctx)
        return ((H.has_effect(H.u(ctx), "grabbed", "arm_r")) or (H.has_effect(H.u(ctx), "grabbed", "arm_l"))) and (not (H.char_has_flag(H.u(ctx), "SUBTLE_SPELL")))
    end

    EOC["EOC_GRABBED_ARMS_MAKES_SOMATIC_SPELLS_HARDER"] = function(ctx)
    if ((H.has_effect(H.u(ctx), "grabbed", "arm_r")) or (H.has_effect(H.u(ctx), "grabbed", "arm_l"))) and (not (H.char_has_flag(H.u(ctx), "SUBTLE_SPELL"))) then
        H.set_spell_adj(H.u(ctx), "difficulty", "", "", "magiclysm", ((H.creature_effect_intensity(H.u(ctx), "grabbed", "arm_l") + H.creature_effect_intensity(H.u(ctx), "grabbed", "arm_r")) / 10), "=")
        return true
    end
    return false
    end

    COND["EOC_GRABBED_HANDS_MAKES_SOMATIC_SPELLS_HARDER"] = function(ctx)
        return ((H.has_effect(H.u(ctx), "grabbed", "hand_r")) or (H.has_effect(H.u(ctx), "grabbed", "hand_l"))) and (not (H.char_has_flag(H.u(ctx), "SUBTLE_SPELL")))
    end

    EOC["EOC_GRABBED_HANDS_MAKES_SOMATIC_SPELLS_HARDER"] = function(ctx)
    if ((H.has_effect(H.u(ctx), "grabbed", "hand_r")) or (H.has_effect(H.u(ctx), "grabbed", "hand_l"))) and (not (H.char_has_flag(H.u(ctx), "SUBTLE_SPELL"))) then
        H.set_spell_adj(H.u(ctx), "difficulty", "", "", "magiclysm", ((H.creature_effect_intensity(H.u(ctx), "grabbed", "hand_l") + H.creature_effect_intensity(H.u(ctx), "grabbed", "hand_r")) / 5), "=")
        return true
    end
    return false
    end

    EOC["EOC_KELVINIST_HEAT_FOOD_SPELL"] = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "manual", nil, { { category = "food" }, { category = "drink" } }, { "EOC_KELVINIST_HEAT_FOOD_SPELL_ITEM" }, {  })
    return true
    end

    EOC["EOC_KELVINIST_HEAT_FOOD_SPELL_ITEM"] = function(ctx)
    do local _g = H.safe_id('json_flag', "HOT"); if H.npc(ctx) and _g then services.items.set_flag(H.npc(ctx), _g, true) end end
    do local _g = H.safe_id('json_flag', "FROZEN"); if H.npc(ctx) and _g then services.items.set_flag(H.npc(ctx), _g, false) end end
    return true
    end

    COND["EOC_KELVINIST_SET_EVERYONE_ON_FIRE"] = function(ctx)
        return (ctx:has_speaker()) == true
    end

    EOC["EOC_KELVINIST_SET_EVERYONE_ON_FIRE"] = function(ctx)
    if ctx:has_speaker() then
        H.set_var("actor", H.u(ctx), ctx, "kelvinist_explosion_level", H.char_spell_level(H.npc(ctx), "kelvinist_set_everyone_on_fire"))
        H.eoc_cast_spell(H.u(ctx), "kelvinist_set_everyone_on_fire_secondary", false, { hit_self = true, min_level = math.floor(H.var_num(H.u(ctx), "kelvinist_explosion_level")) })
        return true
    end
    return false
    end

    COND["EOC_MAGICLYSM_BROKEN_LIMBS_MAKES_SOMATIC_SPELLS_HARDER"] = function(ctx)
        return ((H.has_effect(H.u(ctx), "disabled", "arm_r")) or (H.has_effect(H.u(ctx), "disabled", "arm_l"))) and (not (H.char_has_flag(H.u(ctx), "SUBTLE_SPELL")))
    end

    EOC["EOC_MAGICLYSM_BROKEN_LIMBS_MAKES_SOMATIC_SPELLS_HARDER"] = function(ctx)
    if ((H.has_effect(H.u(ctx), "disabled", "arm_r")) or (H.has_effect(H.u(ctx), "disabled", "arm_l"))) and (not (H.char_has_flag(H.u(ctx), "SUBTLE_SPELL"))) then
        if ((H.has_effect(H.u(ctx), "disabled", "arm_r")) or (H.has_effect(H.u(ctx), "disabled", "arm_l"))) and (not ((H.has_effect(H.u(ctx), "disabled", "arm_r")) and (H.has_effect(H.u(ctx), "disabled", "arm_l")))) then
            H.set_spell_adj(H.u(ctx), "difficulty", "", "", "magiclysm", 10, "=")
        end
        if (H.has_effect(H.u(ctx), "disabled", "arm_r")) and (H.has_effect(H.u(ctx), "disabled", "arm_l")) then
            H.set_spell_adj(H.u(ctx), "difficulty", "", "", "magiclysm", 30, "=")
        end
        return true
    end
    return false
    end

    EOC["EOC_MAGUS_DIAMOND_IMBUEMENT"] = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "manual", nil, { { category = "weapons" } }, { "EOC_MAGUS_DIAMOND_IMBUEMENT_ITEM" }, {  })
    return true
    end

    EOC["EOC_MAGUS_FAR_HAND_PULL_CREATURE"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "magus_far_hand_pull_creatures", false, { targeted = true })
    return true
    end

    EOC["EOC_MAGUS_MARK"] = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "actor", "magus_teleport_mark", nil, nil, nil, { min_radius = 0, max_radius = 0 }, nil, false, true, {  }, {  })
    services.messages.add(ctx:expand_text(services.translate("As you make the gestures and recite the incantation, a brief glow fills your surroundings.")), "good")
    return true
    end

    COND["EOC_MAGUS_PUSH_NEARBY_ENEMIES_BACK"] = function(ctx)
        return (ctx:has_speaker()) == true
    end

    EOC["EOC_MAGUS_PUSH_NEARBY_ENEMIES_BACK"] = function(ctx)
    if ctx:has_speaker() then
        H.eoc_loc_var(H.npc(ctx), ctx, "context", "player_position", nil, nil, nil, nil, nil, false, true, {  }, {  })
        H.set_var("context", nil, ctx, "push_nearby_enemies_power_level", H.char_spell_level(H.npc(ctx), "magus_push_nearby_enemies_back"))
        H.set_var("context", nil, ctx, "telekinesis_weight_ratio", 55)
        H.set_var("context", nil, ctx, "weight_ratio", ((((ctx:get_number("push_nearby_enemies_power_level") or 0) * (ctx:get_number("telekinesis_weight_ratio") or 0)) + ((ctx:get_number("telekinesis_weight_ratio") or 0) / 2)) / (H.creature_weight(H.u(ctx)) / 1000000)))
        H.set_var("context", nil, ctx, "telekinesis_shove_spell_level", H.clamp_num((((ctx:get_number("weight_ratio") or 0) - 1) * 1.5), 0, 20))
        if services.random.native_probability(((ctx:get_number("weight_ratio") or 0) * 1000), (1000)) then
            H.eoc_add_effect(H.u(ctx), "downed", 2, nil, nil, nil)
        end
        if H.u(ctx) then services.characters.knockback(H.u(ctx), { force = math.floor((ctx:get_number("telekinesis_shove_spell_level") or 0)), stun = 2, dam_mult = math.floor((1 + ((ctx:get_number("telekinesis_shove_spell_level") or 0) * 0.4))), direction = H.get_tripoint_var("context", nil, ctx, "player_position") }) end
        return true
    end
    return false
    end

    EOC["EOC_MAGUS_RECALL"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("You shout out the word of recall and suddenly you are somewhere else.")), "good")
    H.teleport_to_var(ctx, "actor", H.u(ctx), "magus_teleport_mark")
    return true
    end

    COND["EOC_MAGUS_STOP_ATTACK_SHIELD"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_magus_mageshield")
    end

    EOC["EOC_MAGUS_STOP_ATTACK_SHIELD"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_magus_mageshield") then
        do local _eg = H.safe_id('effect', "effect_magus_mageshield"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    COND["EOC_MANA_FLASH_SPELLCASTING_FINISH"] = function(ctx)
        return (("NONE" == (H.var_str("context", nil, ctx, "school", ""))) or ("ANIMIST" == (H.var_str("context", nil, ctx, "school", ""))) or ("BIOMANCER" == (H.var_str("context", nil, ctx, "school", ""))) or ("DRUID" == (H.var_str("context", nil, ctx, "school", ""))) or ("EARTHSHAPER" == (H.var_str("context", nil, ctx, "school", ""))) or ("KELVINIST" == (H.var_str("context", nil, ctx, "school", ""))) or ("MAGUS" == (H.var_str("context", nil, ctx, "school", ""))) or ("STORMSHAPER" == (H.var_str("context", nil, ctx, "school", ""))) or ("TECHNOMANCER" == (H.var_str("context", nil, ctx, "school", ""))) or ("ALCHEMIST" == (H.var_str("context", nil, ctx, "school", ""))) or ("ARTIFICER" == (H.var_str("context", nil, ctx, "school", ""))) or ("BIOTEK" == (H.var_str("context", nil, ctx, "school", ""))) or ("BLOOD_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("BOREAL_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("CLEANSING_FLAME" == (H.var_str("context", nil, ctx, "school", ""))) or ("CRUSADER" == (H.var_str("context", nil, ctx, "school", ""))) or ("EARTH_ELEMENTAL" == (H.var_str("context", nil, ctx, "school", ""))) or ("FIRE_ELEMENTAL" == (H.var_str("context", nil, ctx, "school", ""))) or ("FORCE_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("GAIAS_CHOSEN" == (H.var_str("context", nil, ctx, "school", ""))) or ("GOLEMANCER" == (H.var_str("context", nil, ctx, "school", ""))) or ("GLACIER_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("GRAVITY_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("ICE_ELEMENTAL" == (H.var_str("context", nil, ctx, "school", ""))) or ("ILLUSIONIST" == (H.var_str("context", nil, ctx, "school", ""))) or ("MAGNETISM_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("OVERCLOCKER" == (H.var_str("context", nil, ctx, "school", ""))) or ("PERMAFROST_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("RADIATION_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("SHAMAN" == (H.var_str("context", nil, ctx, "school", ""))) or ("SHAPESHIFTER" == (H.var_str("context", nil, ctx, "school", ""))) or ("SOULFIRE" == (H.var_str("context", nil, ctx, "school", ""))) or ("STORM_ELEMENTAL" == (H.var_str("context", nil, ctx, "school", ""))) or ("STORMCALLER" == (H.var_str("context", nil, ctx, "school", ""))) or ("SUN_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("TUNDRA_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("VOID_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("VULCANIST" == (H.var_str("context", nil, ctx, "school", ""))) or ("WITHER_MAGE" == (H.var_str("context", nil, ctx, "school", "")))) and (H.char_has_trait(H.u(ctx), "MANA_LUM_FLASH") == 1)
    end

    EOC["EOC_MANA_FLASH_SPELLCASTING_FINISH"] = function(ctx)
    if (("NONE" == (H.var_str("context", nil, ctx, "school", ""))) or ("ANIMIST" == (H.var_str("context", nil, ctx, "school", ""))) or ("BIOMANCER" == (H.var_str("context", nil, ctx, "school", ""))) or ("DRUID" == (H.var_str("context", nil, ctx, "school", ""))) or ("EARTHSHAPER" == (H.var_str("context", nil, ctx, "school", ""))) or ("KELVINIST" == (H.var_str("context", nil, ctx, "school", ""))) or ("MAGUS" == (H.var_str("context", nil, ctx, "school", ""))) or ("STORMSHAPER" == (H.var_str("context", nil, ctx, "school", ""))) or ("TECHNOMANCER" == (H.var_str("context", nil, ctx, "school", ""))) or ("ALCHEMIST" == (H.var_str("context", nil, ctx, "school", ""))) or ("ARTIFICER" == (H.var_str("context", nil, ctx, "school", ""))) or ("BIOTEK" == (H.var_str("context", nil, ctx, "school", ""))) or ("BLOOD_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("BOREAL_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("CLEANSING_FLAME" == (H.var_str("context", nil, ctx, "school", ""))) or ("CRUSADER" == (H.var_str("context", nil, ctx, "school", ""))) or ("EARTH_ELEMENTAL" == (H.var_str("context", nil, ctx, "school", ""))) or ("FIRE_ELEMENTAL" == (H.var_str("context", nil, ctx, "school", ""))) or ("FORCE_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("GAIAS_CHOSEN" == (H.var_str("context", nil, ctx, "school", ""))) or ("GOLEMANCER" == (H.var_str("context", nil, ctx, "school", ""))) or ("GLACIER_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("GRAVITY_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("ICE_ELEMENTAL" == (H.var_str("context", nil, ctx, "school", ""))) or ("ILLUSIONIST" == (H.var_str("context", nil, ctx, "school", ""))) or ("MAGNETISM_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("OVERCLOCKER" == (H.var_str("context", nil, ctx, "school", ""))) or ("PERMAFROST_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("RADIATION_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("SHAMAN" == (H.var_str("context", nil, ctx, "school", ""))) or ("SHAPESHIFTER" == (H.var_str("context", nil, ctx, "school", ""))) or ("SOULFIRE" == (H.var_str("context", nil, ctx, "school", ""))) or ("STORM_ELEMENTAL" == (H.var_str("context", nil, ctx, "school", ""))) or ("STORMCALLER" == (H.var_str("context", nil, ctx, "school", ""))) or ("SUN_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("TUNDRA_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("VOID_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("VULCANIST" == (H.var_str("context", nil, ctx, "school", ""))) or ("WITHER_MAGE" == (H.var_str("context", nil, ctx, "school", "")))) and (H.char_has_trait(H.u(ctx), "MANA_LUM_FLASH") == 1) then
        if services.random.native_probability((1), (100)) then
            H.eoc_add_effect(H.u(ctx), "effect_manatouched_mana_flash_active", ((5 * (ctx:get_number("difficulty") or 0)) * services.random.native_float(0.5, 2)), nil, nil, nil)
            services.messages.add(ctx:expand_text(services.translate("Your ley lines flare up!")), "mixed")
        end
        return true
    end
    return false
    end

    COND["EOC_MANA_LEECH_PLAYER_NOT_WORN"] = function(ctx)
        return (not (H.char_is_wearing(H.u(ctx), "mana_leech_shackle"))) and H.char_has_item(H.u(ctx), "mana_leech_shackle")
    end

    EOC["EOC_MANA_LEECH_PLAYER_NOT_WORN"] = function(ctx)
    if (not (H.char_is_wearing(H.u(ctx), "mana_leech_shackle"))) and H.char_has_item(H.u(ctx), "mana_leech_shackle") then
        do local g = H.safe_id('item', "mana_leech_shackle"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        H.eoc_spawn_item(H.u(ctx), "mana_leech_shackle_unlocked", 1, false, false, nil)
        return true
    end
    return false
    end

    COND["EOC_MANA_LEECH_START"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "WEARING_MANA_LEECH") == 1
    end

    EOC["EOC_MANA_LEECH_START"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "WEARING_MANA_LEECH") == 1 then
        H.eoc_cast_spell(H.u(ctx), "gain_mana_leech_shackle", false, nil)
        H.lose_trait(H.u(ctx), "WEARING_MANA_LEECH")
        return true
    end
    return false
    end

    COND["EOC_MANA_LEECH_UNLOCK"] = function(ctx)
        return H.char_is_wearing(H.u(ctx), "mana_leech_shackle")
    end

    EOC["EOC_MANA_LEECH_UNLOCK"] = function(ctx)
    if H.char_is_wearing(H.u(ctx), "mana_leech_shackle") then
        H.consume_item(H.u(ctx), "mana_leech_unlock_scroll", 1, 0)
        do local g = H.safe_id('item', "mana_leech_shackle"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        H.eoc_cast_spell(H.u(ctx), "gain_mana_leech_shackle_unlocked", false, nil)
        services.messages.add(ctx:expand_text(services.translate("As you complete the incantation, your mana-leech shackle becomes loose and inert.  It won't stop you from casting spells anymore.")), "good")
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You are not wearing a mana-leech shackle, so this spell wouldn't do anything for you.")), "info")
        return false
    end
    end

    COND["EOC_MANA_LUM_EXTERNAL_RANDOM_TRIGGER"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "MANA_LUM_EXTERNAL") == 1
    end

    EOC["EOC_MANA_LUM_EXTERNAL_RANDOM_TRIGGER"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "MANA_LUM_EXTERNAL") == 1 then
        if services.random.native_probability((H.char_mana(H.u(ctx), "current")), (H.char_mana(H.u(ctx), "maximum") * 0.75)) then
            H.eoc_add_effect(H.u(ctx), "effect_manatouched_external_mana_luminance", H.rand_int(300, 900), nil, nil, nil)
            services.messages.add(ctx:expand_text(services.translate("The air around you suddenly shimmers with a lambent glow.")), "mixed")
        end
        return true
    end
    return false
    end

    COND["EOC_MANA_LUM_EXTERNAL_SPELLCASTING_FINISH"] = function(ctx)
        return (("NONE" == (H.var_str("context", nil, ctx, "school", ""))) or ("ANIMIST" == (H.var_str("context", nil, ctx, "school", ""))) or ("BIOMANCER" == (H.var_str("context", nil, ctx, "school", ""))) or ("DRUID" == (H.var_str("context", nil, ctx, "school", ""))) or ("EARTHSHAPER" == (H.var_str("context", nil, ctx, "school", ""))) or ("KELVINIST" == (H.var_str("context", nil, ctx, "school", ""))) or ("MAGUS" == (H.var_str("context", nil, ctx, "school", ""))) or ("STORMSHAPER" == (H.var_str("context", nil, ctx, "school", ""))) or ("TECHNOMANCER" == (H.var_str("context", nil, ctx, "school", ""))) or ("ALCHEMIST" == (H.var_str("context", nil, ctx, "school", ""))) or ("ARTIFICER" == (H.var_str("context", nil, ctx, "school", ""))) or ("BIOTEK" == (H.var_str("context", nil, ctx, "school", ""))) or ("BLOOD_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("BOREAL_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("CLEANSING_FLAME" == (H.var_str("context", nil, ctx, "school", ""))) or ("CRUSADER" == (H.var_str("context", nil, ctx, "school", ""))) or ("EARTH_ELEMENTAL" == (H.var_str("context", nil, ctx, "school", ""))) or ("FIRE_ELEMENTAL" == (H.var_str("context", nil, ctx, "school", ""))) or ("FORCE_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("GAIAS_CHOSEN" == (H.var_str("context", nil, ctx, "school", ""))) or ("GOLEMANCER" == (H.var_str("context", nil, ctx, "school", ""))) or ("GLACIER_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("GRAVITY_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("ICE_ELEMENTAL" == (H.var_str("context", nil, ctx, "school", ""))) or ("ILLUSIONIST" == (H.var_str("context", nil, ctx, "school", ""))) or ("MAGNETISM_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("OVERCLOCKER" == (H.var_str("context", nil, ctx, "school", ""))) or ("PERMAFROST_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("RADIATION_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("SHAMAN" == (H.var_str("context", nil, ctx, "school", ""))) or ("SHAPESHIFTER" == (H.var_str("context", nil, ctx, "school", ""))) or ("SOULFIRE" == (H.var_str("context", nil, ctx, "school", ""))) or ("STORM_ELEMENTAL" == (H.var_str("context", nil, ctx, "school", ""))) or ("STORMCALLER" == (H.var_str("context", nil, ctx, "school", ""))) or ("SUN_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("TUNDRA_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("VOID_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("VULCANIST" == (H.var_str("context", nil, ctx, "school", ""))) or ("WITHER_MAGE" == (H.var_str("context", nil, ctx, "school", "")))) and (H.char_has_trait(H.u(ctx), "MANA_LUM_EXTERNAL") == 1)
    end

    EOC["EOC_MANA_LUM_EXTERNAL_SPELLCASTING_FINISH"] = function(ctx)
    if (("NONE" == (H.var_str("context", nil, ctx, "school", ""))) or ("ANIMIST" == (H.var_str("context", nil, ctx, "school", ""))) or ("BIOMANCER" == (H.var_str("context", nil, ctx, "school", ""))) or ("DRUID" == (H.var_str("context", nil, ctx, "school", ""))) or ("EARTHSHAPER" == (H.var_str("context", nil, ctx, "school", ""))) or ("KELVINIST" == (H.var_str("context", nil, ctx, "school", ""))) or ("MAGUS" == (H.var_str("context", nil, ctx, "school", ""))) or ("STORMSHAPER" == (H.var_str("context", nil, ctx, "school", ""))) or ("TECHNOMANCER" == (H.var_str("context", nil, ctx, "school", ""))) or ("ALCHEMIST" == (H.var_str("context", nil, ctx, "school", ""))) or ("ARTIFICER" == (H.var_str("context", nil, ctx, "school", ""))) or ("BIOTEK" == (H.var_str("context", nil, ctx, "school", ""))) or ("BLOOD_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("BOREAL_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("CLEANSING_FLAME" == (H.var_str("context", nil, ctx, "school", ""))) or ("CRUSADER" == (H.var_str("context", nil, ctx, "school", ""))) or ("EARTH_ELEMENTAL" == (H.var_str("context", nil, ctx, "school", ""))) or ("FIRE_ELEMENTAL" == (H.var_str("context", nil, ctx, "school", ""))) or ("FORCE_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("GAIAS_CHOSEN" == (H.var_str("context", nil, ctx, "school", ""))) or ("GOLEMANCER" == (H.var_str("context", nil, ctx, "school", ""))) or ("GLACIER_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("GRAVITY_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("ICE_ELEMENTAL" == (H.var_str("context", nil, ctx, "school", ""))) or ("ILLUSIONIST" == (H.var_str("context", nil, ctx, "school", ""))) or ("MAGNETISM_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("OVERCLOCKER" == (H.var_str("context", nil, ctx, "school", ""))) or ("PERMAFROST_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("RADIATION_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("SHAMAN" == (H.var_str("context", nil, ctx, "school", ""))) or ("SHAPESHIFTER" == (H.var_str("context", nil, ctx, "school", ""))) or ("SOULFIRE" == (H.var_str("context", nil, ctx, "school", ""))) or ("STORM_ELEMENTAL" == (H.var_str("context", nil, ctx, "school", ""))) or ("STORMCALLER" == (H.var_str("context", nil, ctx, "school", ""))) or ("SUN_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("TUNDRA_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("VOID_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("VULCANIST" == (H.var_str("context", nil, ctx, "school", ""))) or ("WITHER_MAGE" == (H.var_str("context", nil, ctx, "school", "")))) and (H.char_has_trait(H.u(ctx), "MANA_LUM_EXTERNAL") == 1) then
        if services.random.native_probability((H.char_mana(H.u(ctx), "current")), (H.char_mana(H.u(ctx), "maximum") * 15)) then
            H.eoc_add_effect(H.u(ctx), "effect_manatouched_external_mana_luminance", H.rand_int(300, 900), nil, nil, nil)
            services.messages.add(ctx:expand_text(services.translate("The air around you suddenly shimmers with a lambent glow.")), "mixed")
        end
        return true
    end
    return false
    end

    COND["EOC_MANA_OVERLOAD_MAKES_SPELLS_MORE_DIFFICULT"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_mana_overload")
    end

    EOC["EOC_MANA_OVERLOAD_MAKES_SPELLS_MORE_DIFFICULT"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_mana_overload") then
        H.set_spell_adj(H.u(ctx), "difficulty", "", "", "magiclysm", H.creature_effect_intensity(H.u(ctx), "effect_mana_overload"), "=")
        H.set_spell_adj(H.u(ctx), "cost", "", "", "magiclysm", (H.creature_effect_intensity(H.u(ctx), "effect_mana_overload") / 2), "=")
        return true
    end
    return false
    end

    COND["EOC_MC_CASTED_A_SPELL_LEARN_BOOST"] = function(ctx)
        return ("MANA_CRYST_MANA" == (H.var_str("context", nil, ctx, "school", ""))) or ("MANA_SEEKER_BOLTS" == (H.var_str("context", nil, ctx, "school", ""))) or ("ANIMIST" == (H.var_str("context", nil, ctx, "school", ""))) or ("BIOMANCER" == (H.var_str("context", nil, ctx, "school", ""))) or ("DRUID" == (H.var_str("context", nil, ctx, "school", ""))) or ("EARTHSHAPER" == (H.var_str("context", nil, ctx, "school", ""))) or ("KELVINIST" == (H.var_str("context", nil, ctx, "school", ""))) or ("MAGUS" == (H.var_str("context", nil, ctx, "school", ""))) or ("STORMSHAPER" == (H.var_str("context", nil, ctx, "school", ""))) or ("TECHNOMANCER" == (H.var_str("context", nil, ctx, "school", ""))) or ("ALCHEMIST" == (H.var_str("context", nil, ctx, "school", "")))
    end

    EOC["EOC_MC_CASTED_A_SPELL_LEARN_BOOST"] = function(ctx)
    if ("MANA_CRYST_MANA" == (H.var_str("context", nil, ctx, "school", ""))) or ("MANA_SEEKER_BOLTS" == (H.var_str("context", nil, ctx, "school", ""))) or ("ANIMIST" == (H.var_str("context", nil, ctx, "school", ""))) or ("BIOMANCER" == (H.var_str("context", nil, ctx, "school", ""))) or ("DRUID" == (H.var_str("context", nil, ctx, "school", ""))) or ("EARTHSHAPER" == (H.var_str("context", nil, ctx, "school", ""))) or ("KELVINIST" == (H.var_str("context", nil, ctx, "school", ""))) or ("MAGUS" == (H.var_str("context", nil, ctx, "school", ""))) or ("STORMSHAPER" == (H.var_str("context", nil, ctx, "school", ""))) or ("TECHNOMANCER" == (H.var_str("context", nil, ctx, "school", ""))) or ("ALCHEMIST" == (H.var_str("context", nil, ctx, "school", ""))) then
        do local _a, _sp = H.u(ctx), H.var_str("context", nil, ctx, "spell", ""); local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = (((((function() local _g = H.safe_id('spell', H.var_str("context", nil, ctx, "spell", "")); return (_g and services.spells.experience_for_level(_g, math.floor((H.char_spell_level(H.u(ctx), H.var_str("context", nil, ctx, "spell", "")) + 1)))) or 0 end)()) - ((function() local _g = H.safe_id('spell', H.var_str("context", nil, ctx, "spell", "")); return (_g and services.spells.experience_for_level(_g, math.floor(H.char_spell_level(H.u(ctx), H.var_str("context", nil, ctx, "spell", ""))))) or 0 end)())) / H._jm_mc_spell_cost_train_factor(ctx, (ctx:get_number("cost") or 0), 16, 65)) * H._jm_mc_spell_train_focus_factor(ctx, H.char_val_extra(H.u(ctx), "focus"), H.char_spell_level(H.u(ctx), H.var_str("context", nil, ctx, "spell", "")))); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        return true
    end
    return false
    end

    COND["EOC_MC_CASTED_A_SPELL_LEARN_BOOST_ATTUNED"] = function(ctx)
        return ("MANA_CRYST_MANA" == (H.var_str("context", nil, ctx, "school", ""))) or ("MANA_SEEKER_BOLTS" == (H.var_str("context", nil, ctx, "school", ""))) or ("ANIMIST" == (H.var_str("context", nil, ctx, "school", ""))) or ("BIOMANCER" == (H.var_str("context", nil, ctx, "school", ""))) or ("DRUID" == (H.var_str("context", nil, ctx, "school", ""))) or ("EARTHSHAPER" == (H.var_str("context", nil, ctx, "school", ""))) or ("KELVINIST" == (H.var_str("context", nil, ctx, "school", ""))) or ("MAGUS" == (H.var_str("context", nil, ctx, "school", ""))) or ("STORMSHAPER" == (H.var_str("context", nil, ctx, "school", ""))) or ("TECHNOMANCER" == (H.var_str("context", nil, ctx, "school", ""))) or ("ALCHEMIST" == (H.var_str("context", nil, ctx, "school", ""))) or ("ARTIFICER" == (H.var_str("context", nil, ctx, "school", ""))) or ("BLOOD_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("BOREAL_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("CLEANSING_FLAME" == (H.var_str("context", nil, ctx, "school", ""))) or ("CRUSADER" == (H.var_str("context", nil, ctx, "school", ""))) or ("EARTH_ELEMENTAL" == (H.var_str("context", nil, ctx, "school", ""))) or ("FIRE_ELEMENTAL" == (H.var_str("context", nil, ctx, "school", ""))) or ("FORCE_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("GAIAS_CHOSEN" == (H.var_str("context", nil, ctx, "school", ""))) or ("GLACIER_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("GOLEMANCER" == (H.var_str("context", nil, ctx, "school", ""))) or ("GRAVITY_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("ICE_ELEMENTAL" == (H.var_str("context", nil, ctx, "school", ""))) or ("ILLUSIONIST" == (H.var_str("context", nil, ctx, "school", ""))) or ("MAGNETISM_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("OVERCLOCKER" == (H.var_str("context", nil, ctx, "school", ""))) or ("PERMAFROST_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("RADIATION_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("SHAMAN" == (H.var_str("context", nil, ctx, "school", ""))) or ("SHAPESHIFTER" == (H.var_str("context", nil, ctx, "school", ""))) or ("SOULFIRE" == (H.var_str("context", nil, ctx, "school", ""))) or ("STORM_ELEMENTAL" == (H.var_str("context", nil, ctx, "school", ""))) or ("STORMCALLER" == (H.var_str("context", nil, ctx, "school", ""))) or ("SUN_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("TUNDRA_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("VOID_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("VULCANIST" == (H.var_str("context", nil, ctx, "school", ""))) or ("WITHER_MAGE" == (H.var_str("context", nil, ctx, "school", "")))
    end

    EOC["EOC_MC_CASTED_A_SPELL_LEARN_BOOST_ATTUNED"] = function(ctx)
    if ("MANA_CRYST_MANA" == (H.var_str("context", nil, ctx, "school", ""))) or ("MANA_SEEKER_BOLTS" == (H.var_str("context", nil, ctx, "school", ""))) or ("ANIMIST" == (H.var_str("context", nil, ctx, "school", ""))) or ("BIOMANCER" == (H.var_str("context", nil, ctx, "school", ""))) or ("DRUID" == (H.var_str("context", nil, ctx, "school", ""))) or ("EARTHSHAPER" == (H.var_str("context", nil, ctx, "school", ""))) or ("KELVINIST" == (H.var_str("context", nil, ctx, "school", ""))) or ("MAGUS" == (H.var_str("context", nil, ctx, "school", ""))) or ("STORMSHAPER" == (H.var_str("context", nil, ctx, "school", ""))) or ("TECHNOMANCER" == (H.var_str("context", nil, ctx, "school", ""))) or ("ALCHEMIST" == (H.var_str("context", nil, ctx, "school", ""))) or ("ARTIFICER" == (H.var_str("context", nil, ctx, "school", ""))) or ("BLOOD_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("BOREAL_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("CLEANSING_FLAME" == (H.var_str("context", nil, ctx, "school", ""))) or ("CRUSADER" == (H.var_str("context", nil, ctx, "school", ""))) or ("EARTH_ELEMENTAL" == (H.var_str("context", nil, ctx, "school", ""))) or ("FIRE_ELEMENTAL" == (H.var_str("context", nil, ctx, "school", ""))) or ("FORCE_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("GAIAS_CHOSEN" == (H.var_str("context", nil, ctx, "school", ""))) or ("GLACIER_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("GOLEMANCER" == (H.var_str("context", nil, ctx, "school", ""))) or ("GRAVITY_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("ICE_ELEMENTAL" == (H.var_str("context", nil, ctx, "school", ""))) or ("ILLUSIONIST" == (H.var_str("context", nil, ctx, "school", ""))) or ("MAGNETISM_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("OVERCLOCKER" == (H.var_str("context", nil, ctx, "school", ""))) or ("PERMAFROST_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("RADIATION_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("SHAMAN" == (H.var_str("context", nil, ctx, "school", ""))) or ("SHAPESHIFTER" == (H.var_str("context", nil, ctx, "school", ""))) or ("SOULFIRE" == (H.var_str("context", nil, ctx, "school", ""))) or ("STORM_ELEMENTAL" == (H.var_str("context", nil, ctx, "school", ""))) or ("STORMCALLER" == (H.var_str("context", nil, ctx, "school", ""))) or ("SUN_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("TUNDRA_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("VOID_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) or ("VULCANIST" == (H.var_str("context", nil, ctx, "school", ""))) or ("WITHER_MAGE" == (H.var_str("context", nil, ctx, "school", ""))) then
        do local _a, _sp = H.u(ctx), H.var_str("context", nil, ctx, "spell", ""); local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = (((((function() local _g = H.safe_id('spell', H.var_str("context", nil, ctx, "spell", "")); return (_g and services.spells.experience_for_level(_g, math.floor((H.char_spell_level(H.u(ctx), H.var_str("context", nil, ctx, "spell", "")) + 1)))) or 0 end)()) - ((function() local _g = H.safe_id('spell', H.var_str("context", nil, ctx, "spell", "")); return (_g and services.spells.experience_for_level(_g, math.floor(H.char_spell_level(H.u(ctx), H.var_str("context", nil, ctx, "spell", ""))))) or 0 end)())) / H._jm_mc_spell_cost_train_factor(ctx, (ctx:get_number("cost") or 0), 20, 75)) * H._jm_mc_spell_train_focus_factor(ctx, H.char_val_extra(H.u(ctx), "focus"), H.char_spell_level(H.u(ctx), H.var_str("context", nil, ctx, "spell", "")))); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        return true
    end
    return false
    end

    COND["EOC_MC_CASTED_A_SPELL_LEARN_BOOST_BIOTEK"] = function(ctx)
        return ("BIOTEK" == (H.var_str("context", nil, ctx, "school", "")))
    end

    EOC["EOC_MC_CASTED_A_SPELL_LEARN_BOOST_BIOTEK"] = function(ctx)
    if "BIOTEK" == (H.var_str("context", nil, ctx, "school", "")) then
        do local _a, _sp = H.u(ctx), H.var_str("context", nil, ctx, "spell", ""); local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = (((((function() local _g = H.safe_id('spell', H.var_str("context", nil, ctx, "spell", "")); return (_g and services.spells.experience_for_level(_g, math.floor((H.char_spell_level(H.u(ctx), H.var_str("context", nil, ctx, "spell", "")) + 1)))) or 0 end)()) - ((function() local _g = H.safe_id('spell', H.var_str("context", nil, ctx, "spell", "")); return (_g and services.spells.experience_for_level(_g, math.floor(H.char_spell_level(H.u(ctx), H.var_str("context", nil, ctx, "spell", ""))))) or 0 end)())) * ((ctx:get_number("cost") or 0) / 5000)) * H._jm_mc_spell_train_focus_factor(ctx, H.char_val_extra(H.u(ctx), "focus"), H.char_spell_level(H.u(ctx), H.var_str("context", nil, ctx, "spell", "")))); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        return true
    end
    return false
    end

    COND["EOC_MC_CASTED_A_SPELL_LEARN_BOOST_CLASSLESS"] = function(ctx)
        return ("crystallize_mana" == (H.var_str("context", nil, ctx, "spell", ""))) or ("dark_sight" == (H.var_str("context", nil, ctx, "spell", ""))) or ("megablast" == (H.var_str("context", nil, ctx, "spell", ""))) or ("create_atomic_light" == (H.var_str("context", nil, ctx, "spell", ""))) or ("blinding_flash" == (H.var_str("context", nil, ctx, "spell", ""))) or ("ethereal_grasp" == (H.var_str("context", nil, ctx, "spell", ""))) or ("obfuscated_body" == (H.var_str("context", nil, ctx, "spell", ""))) or ("obfuscated_body_plus" == (H.var_str("context", nil, ctx, "spell", ""))) or ("protection_aura" == (H.var_str("context", nil, ctx, "spell", ""))) or ("protection_aura_plus" == (H.var_str("context", nil, ctx, "spell", ""))) or ("translocate_self" == (H.var_str("context", nil, ctx, "spell", ""))) or ("acid_resistance" == (H.var_str("context", nil, ctx, "spell", ""))) or ("acid_resistance_greater" == (H.var_str("context", nil, ctx, "spell", ""))) or ("thought_shield" == (H.var_str("context", nil, ctx, "spell", ""))) or ("thought_shield_plus" == (H.var_str("context", nil, ctx, "spell", ""))) or ("sound_bomb" == (H.var_str("context", nil, ctx, "spell", ""))) or ("classless_watch_spell" == (H.var_str("context", nil, ctx, "spell", ""))) or ("classless_clean_clothing_and_self" == (H.var_str("context", nil, ctx, "spell", ""))) or ("classless_easy_sleep_spell" == (H.var_str("context", nil, ctx, "spell", ""))) or ("classless_dispel_magic" == (H.var_str("context", nil, ctx, "spell", ""))) or ("classless_disjunction" == (H.var_str("context", nil, ctx, "spell", "")))
    end

    EOC["EOC_MC_CASTED_A_SPELL_LEARN_BOOST_CLASSLESS"] = function(ctx)
    if ("crystallize_mana" == (H.var_str("context", nil, ctx, "spell", ""))) or ("dark_sight" == (H.var_str("context", nil, ctx, "spell", ""))) or ("megablast" == (H.var_str("context", nil, ctx, "spell", ""))) or ("create_atomic_light" == (H.var_str("context", nil, ctx, "spell", ""))) or ("blinding_flash" == (H.var_str("context", nil, ctx, "spell", ""))) or ("ethereal_grasp" == (H.var_str("context", nil, ctx, "spell", ""))) or ("obfuscated_body" == (H.var_str("context", nil, ctx, "spell", ""))) or ("obfuscated_body_plus" == (H.var_str("context", nil, ctx, "spell", ""))) or ("protection_aura" == (H.var_str("context", nil, ctx, "spell", ""))) or ("protection_aura_plus" == (H.var_str("context", nil, ctx, "spell", ""))) or ("translocate_self" == (H.var_str("context", nil, ctx, "spell", ""))) or ("acid_resistance" == (H.var_str("context", nil, ctx, "spell", ""))) or ("acid_resistance_greater" == (H.var_str("context", nil, ctx, "spell", ""))) or ("thought_shield" == (H.var_str("context", nil, ctx, "spell", ""))) or ("thought_shield_plus" == (H.var_str("context", nil, ctx, "spell", ""))) or ("sound_bomb" == (H.var_str("context", nil, ctx, "spell", ""))) or ("classless_watch_spell" == (H.var_str("context", nil, ctx, "spell", ""))) or ("classless_clean_clothing_and_self" == (H.var_str("context", nil, ctx, "spell", ""))) or ("classless_easy_sleep_spell" == (H.var_str("context", nil, ctx, "spell", ""))) or ("classless_dispel_magic" == (H.var_str("context", nil, ctx, "spell", ""))) or ("classless_disjunction" == (H.var_str("context", nil, ctx, "spell", ""))) then
        do local _a, _sp = H.u(ctx), H.var_str("context", nil, ctx, "spell", ""); local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = (((((function() local _g = H.safe_id('spell', H.var_str("context", nil, ctx, "spell", "")); return (_g and services.spells.experience_for_level(_g, math.floor((H.char_spell_level(H.u(ctx), H.var_str("context", nil, ctx, "spell", "")) + 1)))) or 0 end)()) - ((function() local _g = H.safe_id('spell', H.var_str("context", nil, ctx, "spell", "")); return (_g and services.spells.experience_for_level(_g, math.floor(H.char_spell_level(H.u(ctx), H.var_str("context", nil, ctx, "spell", ""))))) or 0 end)())) / H._jm_mc_spell_cost_train_factor(ctx, (ctx:get_number("cost") or 0), 16, 65)) * H._jm_mc_spell_train_focus_factor(ctx, H.char_val_extra(H.u(ctx), "focus"), H.char_spell_level(H.u(ctx), H.var_str("context", nil, ctx, "spell", "")))); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.set_var("global", nil, ctx, "debug_mc_additional_spell_xp", (((((function() local _g = H.safe_id('spell', H.var_str("context", nil, ctx, "spell", "")); return (_g and services.spells.experience_for_level(_g, math.floor((H.char_spell_level(H.u(ctx), H.var_str("context", nil, ctx, "spell", "")) + 1)))) or 0 end)()) - ((function() local _g = H.safe_id('spell', H.var_str("context", nil, ctx, "spell", "")); return (_g and services.spells.experience_for_level(_g, math.floor(H.char_spell_level(H.u(ctx), H.var_str("context", nil, ctx, "spell", ""))))) or 0 end)())) / H._jm_mc_spell_cost_train_factor(ctx, (ctx:get_number("cost") or 0), 16, 65)) * H._jm_mc_spell_train_focus_factor(ctx, H.char_val_extra(H.u(ctx), "focus"), H.char_spell_level(H.u(ctx), H.var_str("context", nil, ctx, "spell", "")))))
        services.messages.add(ctx:expand_text(services.translate("debug_mc_additional_spell_xp: <global_val:debug_mc_additional_spell_xp>")), "debug")
        return true
    end
    return false
    end

    COND["EOC_NO_CASTING_CONVEYANCE_SPELLS_EFFECTS"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "NO_CASTING_CONVEYANCE_SPELLS") == 1
    end

    EOC["EOC_NO_CASTING_CONVEYANCE_SPELLS_EFFECTS"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "NO_CASTING_CONVEYANCE_SPELLS") == 1 then
        H.set_spell_adj(H.u(ctx), "difficulty", "", "", "", 999, "=")
        H.set_spell_adj(H.u(ctx), "cost", "", "", "", 999, "=")
        return true
    end
    return false
    end

    COND["EOC_NO_CASTING_ENERVATION_SPELLS_EFFECTS"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "NO_CASTING_ENERVATION_SPELLS") == 1
    end

    EOC["EOC_NO_CASTING_ENERVATION_SPELLS_EFFECTS"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "NO_CASTING_ENERVATION_SPELLS") == 1 then
        H.set_spell_adj(H.u(ctx), "difficulty", "", "", "", 999, "=")
        H.set_spell_adj(H.u(ctx), "cost", "", "", "", 999, "=")
        return true
    end
    return false
    end

    COND["EOC_NO_CASTING_RESTORATION_SPELLS_EFFECTS"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "NO_CASTING_RESTORATION_SPELLS") == 1
    end

    EOC["EOC_NO_CASTING_RESTORATION_SPELLS_EFFECTS"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "NO_CASTING_RESTORATION_SPELLS") == 1 then
        H.set_spell_adj(H.u(ctx), "difficulty", "", "", "", 999, "=")
        H.set_spell_adj(H.u(ctx), "cost", "", "", "", 999, "=")
        return true
    end
    return false
    end

    COND["EOC_NO_CASTING_TRANSFORMATION_SPELLS_EFFECTS"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "NO_CASTING_TRANSFORMATION_SPELLS") == 1
    end

    EOC["EOC_NO_CASTING_TRANSFORMATION_SPELLS_EFFECTS"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "NO_CASTING_TRANSFORMATION_SPELLS") == 1 then
        H.set_spell_adj(H.u(ctx), "difficulty", "", "", "", 999, "=")
        H.set_spell_adj(H.u(ctx), "cost", "", "", "", 999, "=")
        return true
    end
    return false
    end

    COND["EOC_PERK_PORTAL_STORM_MANA_MUTATOR"] = function(ctx)
        return ((((services.weather.current().weather and services.weather.current().weather.value) == "distant_portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "close_portal_storm")) and (H.char_has_trait(H.u(ctx), "perk_portal_storm_mutator_mana") == 1) and H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF", ctx) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and services.random.native_probability((1), (3))) == true
    end

    EOC["EOC_PERK_PORTAL_STORM_MANA_MUTATOR"] = function(ctx)
    if (((services.weather.current().weather and services.weather.current().weather.value) == "distant_portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "portal_storm") or ((services.weather.current().weather and services.weather.current().weather.value) == "close_portal_storm")) and (H.char_has_trait(H.u(ctx), "perk_portal_storm_mutator_mana") == 1) and H.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF", ctx) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and services.random.native_probability((1), (3)) then
        services.messages.add(ctx:expand_text(services.translate("Your whole body pulses in time with the raging storm.")), "info")
        do local _a, _v = H.u(ctx), "mutagen_manatouched"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 2500; local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 1000; local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        if H.u(ctx) then services.mutations.mutate(H.u(ctx), 0, true) end
        do local _a, _v = H.u(ctx), "mutagen_manatouched"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 2500; local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        do local _a, _v = H.u(ctx), "mutagen"; local _g = H.safe_id('vitamin', _v); if _a and _g then local _r = services.needs.get_vitamin(_a, _g); local _cur = (_r.ok and _r.value) or 0; local _nxt = 1000; local _val = ("-=" == '=') and _nxt or (("-=" == '+=') and (_cur + _nxt) or (("-=" == '-=') and (_cur - _nxt) or (("-=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.needs.set_vitamin(_a, _g, math.floor(_val + 0.5)) end end
        return true
    end
    return false
    end

    COND["EOC_SPELL_GRANT_MANA_ADD1_PART2"] = function(ctx)
        return (services.random.native_int(1, 10) + (H.char_spell_level(H.u(ctx), "mana_upgrade_efficiency_01") + (H.char_skill(H.u(ctx), "spellcraft") / 2))) > (15)
    end

    eoc_spell_grant_mana_add1_part2 = function(ctx)
    if (services.random.native_int(1, 10) + (H.char_spell_level(H.u(ctx), "mana_upgrade_efficiency_01") + (H.char_skill(H.u(ctx), "spellcraft") / 2))) > (15) then
        H.mutate_towards(H.u(ctx), "MANA_ADD1", "MANATOUCHED", false)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("As you intone the final words of the spell, you wait for the change, but nothing happens.  You must need more practice.")), "neutral")
        return false
    end
    end
    EOC["EOC_SPELL_GRANT_MANA_ADD1_PART2"] = eoc_spell_grant_mana_add1_part2

    COND["EOC_SPELL_GRANT_MANA_ADD2_PART2"] = function(ctx)
        return (services.random.native_int(1, 10) + (H.char_spell_level(H.u(ctx), "mana_upgrade_efficiency_02") + (H.char_skill(H.u(ctx), "spellcraft") / 2))) > (15)
    end

    eoc_spell_grant_mana_add2_part2 = function(ctx)
    if (services.random.native_int(1, 10) + (H.char_spell_level(H.u(ctx), "mana_upgrade_efficiency_02") + (H.char_skill(H.u(ctx), "spellcraft") / 2))) > (15) then
        H.mutate_towards(H.u(ctx), "MANA_ADD2", "MANATOUCHED", false)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("As you intone the final words of the spell, you wait for the change, but nothing happens.  You must need more practice.")), "neutral")
        return false
    end
    end
    EOC["EOC_SPELL_GRANT_MANA_ADD2_PART2"] = eoc_spell_grant_mana_add2_part2

    COND["EOC_SPELL_GRANT_MANA_MULT1_PART2"] = function(ctx)
        return (services.random.native_int(1, 10) + (H.char_spell_level(H.u(ctx), "mana_upgrade_sensitivity_01") + (H.char_skill(H.u(ctx), "spellcraft") / 2))) > (15)
    end

    eoc_spell_grant_mana_mult1_part2 = function(ctx)
    if (services.random.native_int(1, 10) + (H.char_spell_level(H.u(ctx), "mana_upgrade_sensitivity_01") + (H.char_skill(H.u(ctx), "spellcraft") / 2))) > (15) then
        H.mutate_towards(H.u(ctx), "MANA_MULT1", "MANATOUCHED", false)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("As you intone the final words of the spell, you wait for the change, but nothing happens.  You must need more practice.")), "neutral")
        return false
    end
    end
    EOC["EOC_SPELL_GRANT_MANA_MULT1_PART2"] = eoc_spell_grant_mana_mult1_part2

    COND["EOC_SPELL_GRANT_MANA_MULT2_PART2"] = function(ctx)
        return (services.random.native_int(1, 10) + (H.char_spell_level(H.u(ctx), "mana_upgrade_sensitivity_02") + (H.char_skill(H.u(ctx), "spellcraft") / 2))) > (15)
    end

    eoc_spell_grant_mana_mult2_part2 = function(ctx)
    if (services.random.native_int(1, 10) + (H.char_spell_level(H.u(ctx), "mana_upgrade_sensitivity_02") + (H.char_skill(H.u(ctx), "spellcraft") / 2))) > (15) then
        H.mutate_towards(H.u(ctx), "MANA_MULT2", "MANATOUCHED", false)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("As you intone the final words of the spell, you wait for the change, but nothing happens.  You must need more practice.")), "neutral")
        return false
    end
    end
    EOC["EOC_SPELL_GRANT_MANA_MULT2_PART2"] = eoc_spell_grant_mana_mult2_part2

    COND["EOC_SPELL_GRANT_MANA_REGEN1_PART2"] = function(ctx)
        return (services.random.native_int(1, 10) + (H.char_spell_level(H.u(ctx), "mana_upgrade_regeneration_01") + (H.char_skill(H.u(ctx), "spellcraft") / 2))) > (15)
    end

    eoc_spell_grant_mana_regen1_part2 = function(ctx)
    if (services.random.native_int(1, 10) + (H.char_spell_level(H.u(ctx), "mana_upgrade_regeneration_01") + (H.char_skill(H.u(ctx), "spellcraft") / 2))) > (15) then
        H.mutate_towards(H.u(ctx), "MANA_REGEN1", "MANATOUCHED", false)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("As you intone the final words of the spell, you wait for the change, but nothing happens.  You must need more practice.")), "neutral")
        return false
    end
    end
    EOC["EOC_SPELL_GRANT_MANA_REGEN1_PART2"] = eoc_spell_grant_mana_regen1_part2

    COND["EOC_SPELL_GRANT_MANA_REGEN2_PART2"] = function(ctx)
        return (services.random.native_int(1, 10) + (H.char_spell_level(H.u(ctx), "mana_upgrade_regeneration_02") + (H.char_skill(H.u(ctx), "spellcraft") / 2))) > (15)
    end

    eoc_spell_grant_mana_regen2_part2 = function(ctx)
    if (services.random.native_int(1, 10) + (H.char_spell_level(H.u(ctx), "mana_upgrade_regeneration_02") + (H.char_skill(H.u(ctx), "spellcraft") / 2))) > (15) then
        H.mutate_towards(H.u(ctx), "MANA_REGEN2", "MANATOUCHED", false)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("As you intone the final words of the spell, you wait for the change, but nothing happens.  You must need more practice.")), "neutral")
        return false
    end
    end
    EOC["EOC_SPELL_GRANT_MANA_REGEN2_PART2"] = eoc_spell_grant_mana_regen2_part2

    EOC["EOC_TECHNOMANCER_POWER_LINKAGE"] = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "manual", nil, { {  } }, { "EOC_TECHNOMANCER_POWER_LINKAGE_ITEM" }, {  })
    return true
    end

    COND["EOC_THAUMIC_ZOMBIE_MANA_DRAIN"] = function(ctx)
        return H.npc(ctx) ~= nil
    end

    EOC["EOC_THAUMIC_ZOMBIE_MANA_DRAIN"] = function(ctx)
    if H.npc(ctx) ~= nil then
        local _a18 = H.npc(ctx)
        if _a18 then services.spells.set_mana_raw(_a18, math.floor((H.char_mana(_a18, "current")) - (5))) end
        return true
    end
    return false
    end

    COND["EOC_THAUMIC_ZOMBIE_MANA_DRAIN_BITE"] = function(ctx)
        return H.npc(ctx) ~= nil
    end

    EOC["EOC_THAUMIC_ZOMBIE_MANA_DRAIN_BITE"] = function(ctx)
    if H.npc(ctx) ~= nil then
        local _a19 = H.npc(ctx)
        if _a19 then services.spells.set_mana_raw(_a19, math.floor((H.char_mana(_a19, "current")) - (15))) end
        return true
    end
    return false
    end

    COND["EOC_kelvinist_caster_level_boost"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "KELVINIST") == 1
    end

    EOC["EOC_kelvinist_caster_level_boost"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "KELVINIST") == 1 then
        H.set_var("actor", H.u(ctx), ctx, "level_boost", (((function() local g = H.safe_id('item', "kelvinist_booster_1_active"); if not g or not H.u(ctx) then return 0 end; local r = services.inventory.items_of_type(H.u(ctx), g, false); return (r.ok and r.value and #r.value) or 0 end)()) + (((function() local g = H.safe_id('item', "kelvinist_booster_2_active"); if not g or not H.u(ctx) then return 0 end; local r = services.inventory.items_of_type(H.u(ctx), g, false); return (r.ok and r.value and #r.value) or 0 end)()) * 2)))
        H.set_spell_adj(H.u(ctx), "level", "KELVINIST", "", "", H._jm_limit_caster_level_boost(ctx, H.var_num(H.u(ctx), "level_boost"), H.char_school_level(H.u(ctx), "KELVINIST")), "=")
        return true
    end
    return false
    end

    COND["EOC_magus_caster_level_boost"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "MAGUS") == 1
    end

    EOC["EOC_magus_caster_level_boost"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "MAGUS") == 1 then
        H.set_var("actor", H.u(ctx), ctx, "level_boost", (((function() local g = H.safe_id('item', "magus_booster_1_active"); if not g or not H.u(ctx) then return 0 end; local r = services.inventory.items_of_type(H.u(ctx), g, false); return (r.ok and r.value and #r.value) or 0 end)()) + (((function() local g = H.safe_id('item', "magus_booster_2_active"); if not g or not H.u(ctx) then return 0 end; local r = services.inventory.items_of_type(H.u(ctx), g, false); return (r.ok and r.value and #r.value) or 0 end)()) * 2)))
        H.set_spell_adj(H.u(ctx), "level", "MAGUS", "", "", H._jm_limit_caster_level_boost(ctx, H.var_num(H.u(ctx), "level_boost"), H.char_school_level(H.u(ctx), "MAGUS")), "=")
        return true
    end
    return false
    end

    COND["EOC_perk_caster_level_up_kelvinist"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "perk_caster_level_up_kelvinist") == 1
    end

    EOC["EOC_perk_caster_level_up_kelvinist"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "perk_caster_level_up_kelvinist") == 1 then
        H.set_spell_adj(H.u(ctx), "level", "KELVINIST", "", "", 1, "+=")
        return true
    end
    return false
    end

    COND["EOC_perk_caster_level_up_magus"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "perk_caster_level_up_magus") == 1
    end

    EOC["EOC_perk_caster_level_up_magus"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "perk_caster_level_up_magus") == 1 then
        H.set_spell_adj(H.u(ctx), "level", "MAGUS", "", "", 1, "+=")
        return true
    end
    return false
    end

    COND["EOC_perk_caster_level_up_stormshaper"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "perk_caster_level_up_stormshaper") == 1
    end

    EOC["EOC_perk_caster_level_up_stormshaper"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "perk_caster_level_up_stormshaper") == 1 then
        H.set_spell_adj(H.u(ctx), "level", "STORMSHAPER", "", "", 1, "+=")
        return true
    end
    return false
    end

    COND["EOC_perk_caster_level_up_technomancer"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "perk_caster_level_up_technomancer") == 1
    end

    EOC["EOC_perk_caster_level_up_technomancer"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "perk_caster_level_up_technomancer") == 1 then
        H.set_spell_adj(H.u(ctx), "level", "TECHNOMANCER", "", "", 1, "+=")
        return true
    end
    return false
    end

    COND["EOC_stormshaper_caster_level_boost"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "STORMSHAPER") == 1) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true)
    end

    EOC["EOC_stormshaper_caster_level_boost"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "STORMSHAPER") == 1) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) then
        H.set_var("actor", H.u(ctx), ctx, "level_boost", (H.weather_val("precipitation") * 2))
        H.set_spell_adj(H.u(ctx), "level", "STORMSHAPER", "", "", H._jm_limit_caster_level_boost(ctx, H.var_num(H.u(ctx), "level_boost"), H.char_school_level(H.u(ctx), "STORMSHAPER")), "=")
        return true
    end
    return false
    end

    COND["EOC_technomancer_caster_level_boost"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "TECHNOMANCER") == 1
    end

    EOC["EOC_technomancer_caster_level_boost"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "TECHNOMANCER") == 1 then
        H.set_var("actor", H.u(ctx), ctx, "level_boost", (math.max(0, H.creature_effect_intensity(H.u(ctx), "technomancer_cl_booster_effect")) + (((function() local g = H.safe_id('item', "technomancer_booster_2_active"); if not g or not H.u(ctx) then return 0 end; local r = services.inventory.resources(H.u(ctx), g, 1); return (r.ok and r.value and r.value.charges) or 0 end)()) / 5)))
        H.set_spell_adj(H.u(ctx), "level", "TECHNOMANCER", "", "", H._jm_limit_caster_level_boost(ctx, H.var_num(H.u(ctx), "level_boost"), H.char_school_level(H.u(ctx), "TECHNOMANCER")), "=")
        H.set_var("actor", H.u(ctx), ctx, "doodad_boost", math.max(0, (H._jm_limit_caster_level_boost(ctx, H.var_num(H.u(ctx), "level_boost"), H.char_school_level(H.u(ctx), "TECHNOMANCER")) - math.max(0, H.creature_effect_intensity(H.u(ctx), "technomancer_cl_booster_effect")))))
        return true
    end
    return false
    end

    COND["EOC_technomancer_caster_level_boost_finish_casting"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "TECHNOMANCER") == 1) and ("TECHNOMANCER" == (H.var_str("context", nil, ctx, "school", "")))
    end

    EOC["EOC_technomancer_caster_level_boost_finish_casting"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "TECHNOMANCER") == 1) and ("TECHNOMANCER" == (H.var_str("context", nil, ctx, "school", ""))) then
        H.consume_item(H.u(ctx), "technomancer_booster_2_active", 0, (math.floor(H.var_num(H.u(ctx), "doodad_boost")) * 5))
        return true
    end
    return false
    end

    COND["eoc_crystal_spawn"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "MANA_CRYST_MANA") == 1
    end

    EOC["eoc_crystal_spawn"] = function(ctx)
    if H.char_has_trait(H.u(ctx), "MANA_CRYST_MANA") == 1 then
        H.eoc_cast_spell(H.u(ctx), "crystallize_mana_crystal_5", false, nil)
        return true
    else
        H.eoc_cast_spell(H.u(ctx), "crystallize_mana_1", false, nil)
        return false
    end
    end

    EOC["EOC_MAGUS_FAR_HAND_PULL"] = function(ctx)
    do
        local _choices, _targets = {}, {}
        do local _en = (E.cond["EOC_MAGUS_FAR_HAND_PULL_ITEM"] == nil or E.cond["EOC_MAGUS_FAR_HAND_PULL_ITEM"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Grab Item")), description = ctx:expand_text(services.translate("Pick up an item and pull it to you")), enabled = _en, hotkey = "a" }); _targets[tostring(1)] = "EOC_MAGUS_FAR_HAND_PULL_ITEM" end end
        do local _en = (E.cond["EOC_MAGUS_FAR_HAND_PULL_CREATURE"] == nil or E.cond["EOC_MAGUS_FAR_HAND_PULL_CREATURE"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Pull Creature")), description = ctx:expand_text(services.translate("Target a creature and pull it toward you")), enabled = _en, hotkey = "b" }); _targets[tostring(2)] = "EOC_MAGUS_FAR_HAND_PULL_CREATURE" end end
        if #_choices > 0 then
            local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = true })
            if _res and _res.accepted and _res.id and _targets[_res.id] then
                H.run_eoc(_targets[_res.id], ctx)
            end
        end
    end
    return true
    end

    COND["EOC_SPELL_GRANT_MANA_ADD1"] = function(ctx)
        return (not services.gameplay.environment.is_night()) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 1)
    end

    EOC["EOC_SPELL_GRANT_MANA_ADD1"] = function(ctx)
    if (not services.gameplay.environment.is_night()) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 1) then
        eoc_spell_grant_mana_add1_part2(H.sub_ctx(ctx))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You intone the final words of the spell, but without the proper conditions being fulfilled it has no effect.")), "neutral")
        return false
    end
    end

    COND["EOC_SPELL_GRANT_MANA_ADD2"] = function(ctx)
        return (((services.turn() % 86400) / 3600) >= 11) and (((services.turn() % 86400) / 3600) <= 13) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 4)
    end

    EOC["EOC_SPELL_GRANT_MANA_ADD2"] = function(ctx)
    if (((services.turn() % 86400) / 3600) >= 11) and (((services.turn() % 86400) / 3600) <= 13) and (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) >= 4) then
        eoc_spell_grant_mana_add2_part2(H.sub_ctx(ctx))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You intone the final words of the spell, but without the proper conditions being fulfilled it has no effect.")), "neutral")
        return false
    end
    end

    COND["EOC_SPELL_GRANT_MANA_MULT1"] = function(ctx)
        return (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (not (H.char_at_om_location(H.u(ctx), "FACTION_CAMP_ANY"))) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cabin", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "magic_cabin", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "road", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "dirt_road", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "dumpsite", 4) end)()))
    end

    EOC["EOC_SPELL_GRANT_MANA_MULT1"] = function(ctx)
    if (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (not (H.char_at_om_location(H.u(ctx), "FACTION_CAMP_ANY"))) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cabin", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "magic_cabin", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "road", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "dirt_road", 4) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "dumpsite", 4) end)())) then
        eoc_spell_grant_mana_mult1_part2(H.sub_ctx(ctx))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You intone the final words of the spell, but without the proper conditions being fulfilled it has no effect.")), "neutral")
        return false
    end
    end

    COND["EOC_SPELL_GRANT_MANA_MULT2"] = function(ctx)
        return (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (not (H.char_at_om_location(H.u(ctx), "FACTION_CAMP_ANY"))) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cabin", 15) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "magic_cabin", 15) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "road", 15) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "dirt_road", 15) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "dumpsite", 15) end)()))
    end

    EOC["EOC_SPELL_GRANT_MANA_MULT2"] = function(ctx)
    if (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (not (H.char_at_om_location(H.u(ctx), "FACTION_CAMP_ANY"))) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "cabin", 15) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "magic_cabin", 15) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "road", 15) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "dirt_road", 15) end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; return services.overmap.matches_location_near(s.creature.position:project_to('omt'), "dumpsite", 15) end)())) then
        eoc_spell_grant_mana_mult2_part2(H.sub_ctx(ctx))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You intone the final words of the spell, but without the proper conditions being fulfilled it has no effect.")), "neutral")
        return false
    end
    end

    COND["EOC_SPELL_GRANT_MANA_REGEN1"] = function(ctx)
        return ((((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and ((((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "SHALLOW_WATER"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "SHALLOW_WATER") end)()) or ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "DEEP_WATER"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "DEEP_WATER") end)())) and ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "CURRENT"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "CURRENT") end)()) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_sewage" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_water_pool_shallow_outdoors" end)())))) == true
    end

    EOC["EOC_SPELL_GRANT_MANA_REGEN1"] = function(ctx)
    if (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and ((((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "SHALLOW_WATER"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "SHALLOW_WATER") end)()) or ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "DEEP_WATER"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "DEEP_WATER") end)())) and ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "CURRENT"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "CURRENT") end)()) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_sewage" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_water_pool_shallow_outdoors" end)()))) then
        eoc_spell_grant_mana_regen1_part2(H.sub_ctx(ctx))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You intone the final words of the spell, but without the proper conditions being fulfilled it has no effect.")), "neutral")
        return false
    end
    end

    COND["EOC_SPELL_GRANT_MANA_REGEN2"] = function(ctx)
        return ((((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and ((((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "SHALLOW_WATER"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "SHALLOW_WATER") end)()) or ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "DEEP_WATER"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "DEEP_WATER") end)())) and (H.char_at_om_location(H.u(ctx), "generic_river_bank") or H.char_at_om_location(H.u(ctx), "generic_river") or H.char_at_om_location(H.u(ctx), "river_center") or H.char_at_om_location(H.u(ctx), "river") or H.char_at_om_location(H.u(ctx), "river_c_not_ne") or H.char_at_om_location(H.u(ctx), "river_c_not_nw") or H.char_at_om_location(H.u(ctx), "river_c_not_se") or H.char_at_om_location(H.u(ctx), "river_c_not_sw")) and ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "CURRENT"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "CURRENT") end)()) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_sewage" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_water_pool_shallow_outdoors" end)())))) == true
    end

    EOC["EOC_SPELL_GRANT_MANA_REGEN2"] = function(ctx)
    if (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and ((((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "SHALLOW_WATER"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "SHALLOW_WATER") end)()) or ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "DEEP_WATER"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "DEEP_WATER") end)())) and (H.char_at_om_location(H.u(ctx), "generic_river_bank") or H.char_at_om_location(H.u(ctx), "generic_river") or H.char_at_om_location(H.u(ctx), "river_center") or H.char_at_om_location(H.u(ctx), "river") or H.char_at_om_location(H.u(ctx), "river_c_not_ne") or H.char_at_om_location(H.u(ctx), "river_c_not_nw") or H.char_at_om_location(H.u(ctx), "river_c_not_se") or H.char_at_om_location(H.u(ctx), "river_c_not_sw")) and ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "CURRENT"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "CURRENT") end)()) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_sewage" end)())) and (not ((function() local s = H.char_snap(H.u(ctx)); if not s or not s.creature then return false end; local t = services.gameplay.environment.terrain_id(s.creature.position); return t == "t_water_pool_shallow_outdoors" end)()))) then
        eoc_spell_grant_mana_regen2_part2(H.sub_ctx(ctx))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You intone the final words of the spell, but without the proper conditions being fulfilled it has no effect.")), "neutral")
        return false
    end
    end

    COND["EOC_CLEANSING_FLAME_FIRE_FOOSTEPS"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_burning_trail"))
    end

    EOC["EOC_CLEANSING_FLAME_FIRE_FOOSTEPS"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_burning_trail")) then
        H.eoc_add_effect(H.u(ctx), "effect_burning_trail", -1, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_flame_immunity", 2, nil, nil, nil)
        do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_CLEANSING_FLAME_FIRE_FOOSTEPS_2", nil) end end
        return true
    else
        do local _eg = H.safe_id('effect', "effect_burning_trail"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _t = math.max(1, 2); if services.characters then ccb.tasks.after(_t, "eoc:EOC_CLEANSING_FLAME_FIRE_FOOSTEPS_CLEANUP", nil) end end
        return false
    end
    end

    COND["EOC_CLEANSING_FLAME_FIRE_FOOSTEPS_2"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_burning_trail")
    end

    EOC["EOC_CLEANSING_FLAME_FIRE_FOOSTEPS_2"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_burning_trail") then
        eoc_cleansing_flame_fire_foosteps_3(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_CLEANSING_FLAME_FIRE_FOOSTEPS_3"] = function(ctx)
        return H.char_mana(H.u(ctx), "current") >= 1
    end

    eoc_cleansing_flame_fire_foosteps_3 = function(ctx)
    if H.char_mana(H.u(ctx), "current") >= 1 then
        local _a5 = H.u(ctx)
        if _a5 then services.spells.set_mana_raw(_a5, math.floor((H.char_mana(_a5, "current")) - (1))) end
        H.eoc_add_effect(H.u(ctx), "effect_flame_immunity", 2, nil, nil, nil)
        do local _p, _g = (H.creature_snap(H.u(ctx)) or {}).position, H.safe_id('field', "fd_fire"); if _p and _g then services.gameplay.environment.add_field_area(_p, "fd_fire", { radius = 0, intensity = 1 }) end end
        do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_CLEANSING_FLAME_FIRE_FOOSTEPS_2", nil) end end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You do not have enough mana to fuel your searing footsteps!")), "bad")
        do local _eg = H.safe_id('effect', "effect_burning_trail"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _t = math.max(1, 2); if services.characters then ccb.tasks.after(_t, "eoc:EOC_CLEANSING_FLAME_FIRE_FOOSTEPS_CLEANUP", nil) end end
        return false
    end
    end
    EOC["EOC_CLEANSING_FLAME_FIRE_FOOSTEPS_3"] = eoc_cleansing_flame_fire_foosteps_3

end
