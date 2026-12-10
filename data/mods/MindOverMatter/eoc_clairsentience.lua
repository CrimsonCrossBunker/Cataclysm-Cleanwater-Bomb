-- Domain EOC handlers: MindOverMatter / eoc_clairsentience
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_clair_astral_projection_deactivate
    local eoc_clair_astral_projection_initiate_post_vehicle_check
    local eoc_clair_craft_bonus_switcher
    local eoc_clair_rad_sense_self_report_6
    local eoc_clair_remove_better_senses
    local eoc_clair_remove_clear_sight
    local eoc_clair_remove_craft_bonus
    local eoc_clair_remove_danger_sense
    local eoc_clair_remove_dodge_power
    local eoc_clair_remove_group_tactics
    local eoc_clair_remove_night_eyes
    local eoc_clair_remove_ranged_enhance
    local eoc_clair_remove_see_auras
    local eoc_clair_remove_sense_hostile_creatures
    local eoc_clair_remove_speed_read
    local eoc_powers_in_nether_check_clairsentience_2
    local eoc_clair_rad_sense_self_report_5
    local eoc_clair_rad_sense_self_report_4
    local eoc_clair_rad_sense_self_report_3
    local eoc_clair_rad_sense_self_report_2

    COND["EOC_CLAIR_ASTRAL_PROJECTION_CANT_DO_THAT"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_clair_astral_projection")) and (("ACT_LOCKPICK" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_REPAIR_ITEM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MEND_ITEM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_VEHICLE_REPAIR" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_RELOAD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FIRSTAID" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MILK" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HACKSAW" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BOLTCUTTING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HAIRCUT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_SHAVE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CRACKING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_READ" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_EBOOKSAVE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_TIDY_UP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MOP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_VEHICLE_DECONSTRUCTION" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_VEHICLE_FOLD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_VEHICLE_UNFOLD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BIKERACK_UNRACKING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BIKERACK_RACKING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_DIS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_FISH" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_CRAFT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_CHOP_PLANKS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_CHOP_TREES" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_MINE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_CONSTRUCTION" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_MOP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_READ" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FISH" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_GENERIC_GAME" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_GAME" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_DISASSEMBLE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_FARM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HARVEST" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FIELD_DRESS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_SKIN" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_QUARTER" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_DISSECT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_LONGSALVAGE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BUILD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PICKAXE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HAND_CRANK" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PICKUP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_AUTODRIVE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FERTILIZE_PLOT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MOVE_LOOT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_UNLOAD_LOOT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_INSERT_ITEM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_START_FIRE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_OPEN_GATE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FILL_LIQUID" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_SHEARING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HOTWIRE_CAR" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_AIM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_ATM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_START_ENGINES" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_OXYTORCH" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_TOOLMOD_ADD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CLEAR_RUBBLE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_WASH" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PRYING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CHOP_LOGS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CHOP_PLANKS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_JACKHAMMER" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CHURN" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PLANT_SEED" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_WEAR" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PICKUP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_WIELD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BINDER_COPY_RECIPE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_DATA_HANDLING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FURNITURE_MOVE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_TENT_PLACE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_TENT_DECONSTRUCT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_REEL_CABLE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_SALINE_INFUSE" == (H.var_str("context", nil, ctx, "activity", ""))))
    end

    EOC["EOC_CLAIR_ASTRAL_PROJECTION_CANT_DO_THAT"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_clair_astral_projection")) and (("ACT_LOCKPICK" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_REPAIR_ITEM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MEND_ITEM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_VEHICLE_REPAIR" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_RELOAD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FIRSTAID" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MILK" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HACKSAW" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BOLTCUTTING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HAIRCUT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_SHAVE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CRACKING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_READ" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_EBOOKSAVE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_TIDY_UP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MOP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_VEHICLE_DECONSTRUCTION" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_VEHICLE_FOLD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_VEHICLE_UNFOLD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BIKERACK_UNRACKING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BIKERACK_RACKING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_DIS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_FISH" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_CRAFT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_CHOP_PLANKS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_CHOP_TREES" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_MINE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_CONSTRUCTION" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_MOP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_READ" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FISH" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_GENERIC_GAME" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_GAME" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_DISASSEMBLE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_FARM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HARVEST" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FIELD_DRESS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_SKIN" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_QUARTER" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_DISSECT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_LONGSALVAGE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BUILD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PICKAXE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HAND_CRANK" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PICKUP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_AUTODRIVE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FERTILIZE_PLOT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MOVE_LOOT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_UNLOAD_LOOT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_INSERT_ITEM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_START_FIRE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_OPEN_GATE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FILL_LIQUID" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_SHEARING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HOTWIRE_CAR" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_AIM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_ATM" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_START_ENGINES" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_OXYTORCH" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_TOOLMOD_ADD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CLEAR_RUBBLE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_WASH" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PRYING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CHOP_LOGS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CHOP_PLANKS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_JACKHAMMER" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CHURN" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PLANT_SEED" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_WEAR" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PICKUP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_WIELD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BINDER_COPY_RECIPE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_DATA_HANDLING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FURNITURE_MOVE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_TENT_PLACE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_TENT_DECONSTRUCT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_REEL_CABLE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_SALINE_INFUSE" == (H.var_str("context", nil, ctx, "activity", "")))) then
        if H.u(ctx) then services.activities.cancel(H.u(ctx)) end
        services.messages.add(ctx:expand_text(services.translate("You can't perform that activity while astrally projecting.")), "bad")
        return true
    end
    return false
    end

    eoc_clair_astral_projection_deactivate = function(ctx)
    do local g = H.safe_id('item', "item_clair_astral_projection_cord"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
    do local _eg = H.safe_id('effect', "effect_clair_astral_projection"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "incorporeal"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    H.lose_trait(H.u(ctx), "CLAIR_ASTRAL_PROJECTION_APPEARANCE")
    local _a30 = H.u(ctx)
    local _sn31 = "clair_astral_projection_return"
    local _sg32 = (_sn31 ~= "") and H.safe_id("spell", _sn31) or nil
    if _a30 and _sg32 then services.spells.set_level(_a30, _sg32, -1) end
    H.teleport_to_var(ctx, "actor", H.u(ctx), "clair_astral_projection_original_location")
    H.eoc_map_run_item_eocs(H.u(ctx), ctx, "all", nil, 0, 0, nil, { { id = "body_astral_projection" } }, { "EOC_CLAIR_ASTRAL_PROJECTION_DEACTIVATE_REMOVE_BODY" })
    return true
    end
    EOC["EOC_CLAIR_ASTRAL_PROJECTION_DEACTIVATE"] = eoc_clair_astral_projection_deactivate

    EOC["EOC_CLAIR_ASTRAL_PROJECTION_DEACTIVATE_REMOVE_BODY"] = function(ctx)
    do local t = H.npc(ctx); if t then local cs = H.creature_snap(t); if cs and cs.kind == 'monster' then services.monsters.die(t) else services.characters.die(t) end end end
    return true
    end

    eoc_clair_astral_projection_initiate_post_vehicle_check = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "actor", "clair_astral_projection_original_location", nil, nil, nil, { min_radius = 0, max_radius = 0 }, nil, false, true, {  }, {  })
    H.eoc_add_effect(H.u(ctx), "effect_clair_astral_projection", -1, nil, nil, nil)
    H.eoc_add_effect(H.u(ctx), "incorporeal", -1, nil, nil, nil)
    services.messages.add(ctx:expand_text(services.translate("As you meditate, you feel your spirit slipping free from your body.")), "good")
    do local _g = H.safe_id('mutation', "CLAIR_ASTRAL_PROJECTION_APPEARANCE"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
    H.eoc_spawn_item(H.u(ctx), "body_astral_projection", 1, false, false, nil)
    H.eoc_spawn_item(H.u(ctx), "item_clair_astral_projection_cord", 1, false, true, nil)
    local _a27 = H.u(ctx)
    local _sn28 = "clair_astral_projection_return"
    local _sg29 = (_sn28 ~= "") and H.safe_id("spell", _sn28) or nil
    if _a27 and _sg29 then services.spells.set_level(_a27, _sg29, 0) end
    return true
    end
    EOC["EOC_CLAIR_ASTRAL_PROJECTION_INITIATE_POST_VEHICLE_CHECK"] = eoc_clair_astral_projection_initiate_post_vehicle_check

    COND["EOC_CLAIR_ASTRAL_PROJECTION_MOVEMENT_STAMINA"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_clair_astral_projection")
    end

    EOC["EOC_CLAIR_ASTRAL_PROJECTION_MOVEMENT_STAMINA"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_clair_astral_projection") then
        H.set_char_val_extra(H.u(ctx), "stamina", math.max((75 - (H.char_spell_level(H.u(ctx), "clair_astral_projection") * 3)), 25), "-=")
        return true
    end
    return false
    end

    COND["EOC_CLAIR_BETTER_SENSES_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_clair_better_senses")
    end

    EOC["EOC_CLAIR_BETTER_SENSES_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_clair_better_senses") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 1)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        if H.char_spell_level(H.u(ctx), "clair_better_senses") >= 1 then
            do local _a, _sp = H.u(ctx), "clair_better_senses"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        else
            do local _a, _sp = H.u(ctx), "clair_better_senses_knack"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int((((H.char_spell_level(H.u(ctx), "clair_better_senses") + H.char_spell_level(H.u(ctx), "clair_better_senses_knack")) * 215) + 595) * H._jm_psionic_power_modifiers(ctx), (((H.char_spell_level(H.u(ctx), "clair_better_senses") + H.char_spell_level(H.u(ctx), "clair_better_senses_knack")) * 482) + 1264) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_CLAIR_BETTER_SENSES_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_CLAIR_CLEAR_SIGHT_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_clair_clear_sight")
    end

    EOC["EOC_CLAIR_CLEAR_SIGHT_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_clair_clear_sight") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 8)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "clair_clear_sight"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "clair_clear_sight") * 12) + 150) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "clair_clear_sight") * 25) + 450) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_CLAIR_CLEAR_SIGHT_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_CLAIR_CRAFTING_ADD_BLINDNESS_WHEN_CRAFTING"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_clair_craft_bonus")) and (("ACT_MULTIPLE_CRAFT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CRAFT" == (H.var_str("context", nil, ctx, "activity", ""))))
    end

    EOC["EOC_CLAIR_CRAFTING_ADD_BLINDNESS_WHEN_CRAFTING"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_clair_craft_bonus")) and (("ACT_MULTIPLE_CRAFT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CRAFT" == (H.var_str("context", nil, ctx, "activity", "")))) then
        H.eoc_add_effect(H.u(ctx), "effect_clair_craft_bonus_blindness", 43200, nil, nil, nil)
        services.messages.add(ctx:expand_text(services.translate("You close your eyes as the visions overtake you.")), "mixed")
        return true
    end
    return false
    end

    COND["EOC_CLAIR_CRAFTING_REMOVE_BLINDNESS_WHEN_DONE_CRAFTING"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_clair_craft_bonus")) and (H.has_effect(H.u(ctx), "effect_clair_craft_bonus_blindness")) and (("ACT_MULTIPLE_CRAFT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CRAFT" == (H.var_str("context", nil, ctx, "activity", ""))))
    end

    EOC["EOC_CLAIR_CRAFTING_REMOVE_BLINDNESS_WHEN_DONE_CRAFTING"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_clair_craft_bonus")) and (H.has_effect(H.u(ctx), "effect_clair_craft_bonus_blindness")) and (("ACT_MULTIPLE_CRAFT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CRAFT" == (H.var_str("context", nil, ctx, "activity", "")))) then
        do local _eg = H.safe_id('effect', "effect_clair_craft_bonus_blindness"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        services.messages.add(ctx:expand_text(services.translate("You open your eyes as the visions fade.")), "neutral")
        return true
    end
    return false
    end

    COND["EOC_CLAIR_CRAFT_BONUS_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_clair_craft_bonus")
    end

    EOC["EOC_CLAIR_CRAFT_BONUS_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_clair_craft_bonus") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 6)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "clair_craft_bonus"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "clair_craft_bonus") * 250) + 1215) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "clair_craft_bonus") * 600) + 2700) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_CLAIR_CRAFT_BONUS_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    eoc_clair_craft_bonus_switcher = function(ctx)
    do
        local switch_val = H.char_spell_level(H.u(ctx), "clair_craft_bonus")
        if switch_val == 0 then
            do local _g = H.safe_id('mutation', "CLAIR_CRAFT_BONUS_01"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        elseif switch_val == 4 then
            do local _g = H.safe_id('mutation', "CLAIR_CRAFT_BONUS_02"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        elseif switch_val == 8 then
            do local _g = H.safe_id('mutation', "CLAIR_CRAFT_BONUS_03"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        elseif switch_val == 12 then
            do local _g = H.safe_id('mutation', "CLAIR_CRAFT_BONUS_04"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        elseif switch_val == 16 then
            do local _g = H.safe_id('mutation', "CLAIR_CRAFT_BONUS_05"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        elseif switch_val == 20 then
            do local _g = H.safe_id('mutation', "CLAIR_CRAFT_BONUS_06"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        end
    end
    return true
    end
    EOC["EOC_CLAIR_CRAFT_BONUS_SWITCHER"] = eoc_clair_craft_bonus_switcher

    COND["EOC_CLAIR_DANGER_SENSE_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_clair_premonition")
    end

    EOC["EOC_CLAIR_DANGER_SENSE_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_clair_premonition") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 2)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        if H.char_spell_level(H.u(ctx), "clair_danger_sense") >= 1 then
            do local _a, _sp = H.u(ctx), "clair_danger_sense"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        else
            do local _a, _sp = H.u(ctx), "clair_danger_sense_knack"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int((((H.char_spell_level(H.u(ctx), "clair_danger_sense") + H.char_spell_level(H.u(ctx), "clair_danger_sense_knack")) * 303) + 1174) * H._jm_psionic_power_modifiers(ctx), (((H.char_spell_level(H.u(ctx), "clair_danger_sense") + H.char_spell_level(H.u(ctx), "clair_danger_sense_knack")) * 1002) + 2232) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_CLAIR_DANGER_SENSE_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    EOC["EOC_CLAIR_DISCERN_WEAKNESS"] = function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "discern_weakness_clear_intelligence", (((((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0) + 10) / 20))
    H.set_var("actor", H.u(ctx), ctx, "discern_weakness_clear_power_level", H.char_spell_level(H.npc(ctx), "clair_spot_weakness"))
    H.set_var("actor", H.u(ctx), ctx, "nether_attunement_discern_weakness_scaling", H.var_num(H.npc(ctx), "nether_attunement_power_scaling"))
    H.eoc_add_effect(H.u(ctx), "effect_clair_weak_point", services.random.native_float(((((H.var_num(H.u(ctx), "discern_weakness_clear_power_level") * 1.5) + 13.5) * H.var_num(H.u(ctx), "discern_weakness_clear_intelligence")) * H.var_num(H.u(ctx), "nether_attunement_discern_weakness_scaling")), ((((H.var_num(H.u(ctx), "discern_weakness_clear_power_level") * 2.5) + 30) * H.var_num(H.u(ctx), "discern_weakness_clear_intelligence")) * H.var_num(H.u(ctx), "nether_attunement_discern_weakness_scaling"))), nil, nil, nil)
    return true
    end

    COND["EOC_CLAIR_DODGE_POWER_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_clair_dodge")
    end

    EOC["EOC_CLAIR_DODGE_POWER_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_clair_dodge") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 6)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "clair_dodge_power"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "clair_dodge_power") * 9) + 120) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "clair_dodge_power") * 17) + 450) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_CLAIR_DODGE_POWER_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    EOC["EOC_CLAIR_EXAMINE_ITEM_DETECTION"] = function(ctx)
    H.set_var("context", nil, ctx, "artifact_resonance", (((H.char_snap(H.npc(ctx)) or {}).combat or {}).artifact_resonance or 0))
    H.set_var("context", nil, ctx, "resonance_modifier", math.min((H.char_spell_level(H.u(ctx), "clair_examine_item") + H.char_spell_level(H.u(ctx), "clair_examine_item_knack")), 10))
    H.set_var("context", nil, ctx, "resonance_modifier", ((10 - (ctx:get_number("resonance_modifier") or 0)) / 50))
    H.set_var("context", nil, ctx, "artifact_resonance", ((ctx:get_number("artifact_resonance") or 0) * services.random.native_float((1 - (ctx:get_number("resonance_modifier") or 0)), (1 + (ctx:get_number("resonance_modifier") or 0)))))
    if (ctx:get_number("artifact_resonance") or 0) > 0 then
        services.messages.add(ctx:expand_text(services.translate("The strange object has an otherworldly resonance about it (about <color_light_cyan><context_val:artifact_resonance></color> resonance ).")), "neutral")
    end
    if H.char_has_flag(H.npc(ctx), "FIFTH_SUN_TECHNOLOGY") then
        services.messages.add(ctx:expand_text(services.translate("You have a sense of vast distances from this object, as though it came from a place you would never find on any map.  For a moment, you see an eagle stooping over a snake, wings flashing in the sun, and a vast shape moving through the void between the stars.")), "neutral")
    end
    return true
    end

    EOC["EOC_CLAIR_EXAMINE_ITEM_INITIATE"] = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "manual", nil, nil, { "EOC_CLAIR_EXAMINE_ITEM_DETECTION" }, {  })
    return true
    end

    COND["EOC_CLAIR_GROUP_TACTICS_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_clair_group_tactics_self")
    end

    EOC["EOC_CLAIR_GROUP_TACTICS_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_clair_group_tactics_self") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 9)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "clair_group_tactics"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "clair_group_tactics") * 9) + 60) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "clair_group_tactics") * 23) + 180) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_CLAIR_GROUP_TACTICS_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_CLAIR_MATRIX_BOOST"] = function(ctx)
        return (((H.char_has_trait(H.u(ctx), "CLAIRSENTIENT") == 1) or (H.char_has_trait(H.u(ctx), "PSYCHIC_KNACK") == 1)) and ((function() local fg = H.safe_id('json_flag', "MATRIX_CRYSTAL_CLAIRSENTIENCE"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)())) == true
    end

    EOC["EOC_CLAIR_MATRIX_BOOST"] = function(ctx)
    if ((H.char_has_trait(H.u(ctx), "CLAIRSENTIENT") == 1) or (H.char_has_trait(H.u(ctx), "PSYCHIC_KNACK") == 1)) and ((function() local fg = H.safe_id('json_flag', "MATRIX_CRYSTAL_CLAIRSENTIENCE"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)()) then
        H.set_spell_adj(H.u(ctx), "caster_level", "CLAIRSENTIENT", "", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "clair_better_senses_knack", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "clair_danger_sense_knack", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "clair_examine_item_knack", "", 6, "=")
        H.set_spell_adj(H.u(ctx), "caster_level", "", "clair_astral_projection_knack", "", 6, "=")
        return true
    end
    return false
    end

    COND["EOC_CLAIR_NIGHT_EYES_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_clair_night_eyes")
    end

    EOC["EOC_CLAIR_NIGHT_EYES_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_clair_night_eyes") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 1)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "clair_night_vision"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "clair_night_vision") * 150) + 290) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "clair_night_vision") * 270) + 980) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_CLAIR_NIGHT_EYES_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    EOC["EOC_CLAIR_RAD_SENSE_OUTSIDE"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "clair_sense_rads_outside", false, nil)
    H.eoc_cast_spell(H.u(ctx), "clair_sense_rads_outside_spawn_item", false, nil)
    return true
    end

    COND["EOC_CLAIR_RAD_SENSE_OUTSIDE_RECURRING"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_clair_sense_rads_self")
    end

    EOC["EOC_CLAIR_RAD_SENSE_OUTSIDE_RECURRING"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_clair_sense_rads_self") then
        do local g = H.safe_id('item', "clair_sense_rad_item"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
        H.eoc_cast_spell(H.u(ctx), "clair_sense_rads_outside_spawn_item", false, nil)
        return true
    end
    return false
    end

    EOC["EOC_CLAIR_RAD_SENSE_SELF"] = function(ctx)
    H.eoc_cast_spell(H.u(ctx), "clair_sense_rads_self", false, nil)
    return true
    end

    COND["EOC_CLAIR_RAD_SENSE_SELF_REPORT_6"] = function(ctx)
        return (((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) >= 501
    end

    eoc_clair_rad_sense_self_report_6 = function(ctx)
    if (((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) >= 501 then
        ccb.presentation.notice(ctx:expand_text(services.translate("Turning your senses on yourself, you see a steady glow all along your muscles and bones.  You are in real trouble if you don't deal with your radiation immediately.")))
        return true
    end
    return false
    end
    EOC["EOC_CLAIR_RAD_SENSE_SELF_REPORT_6"] = eoc_clair_rad_sense_self_report_6

    COND["EOC_CLAIR_RANGED_ENHANCE_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_clair_ranged_enhance")
    end

    EOC["EOC_CLAIR_RANGED_ENHANCE_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_clair_ranged_enhance") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 4)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "clair_ranged_enhance"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "clair_ranged_enhance") * 8) + 210) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "clair_ranged_enhance") * 25) + 640) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_CLAIR_RANGED_ENHANCE_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_CLAIR_REMOVE_BETTER_SENSES"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_clair_better_senses")
    end

    eoc_clair_remove_better_senses = function(ctx)
    if H.has_effect(H.u(ctx), "effect_clair_better_senses") then
        services.messages.add(ctx:expand_text(services.translate("The world now seems separated from you by a thin veil.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_clair_better_senses"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_CLAIR_REMOVE_BETTER_SENSES"] = eoc_clair_remove_better_senses

    COND["EOC_CLAIR_REMOVE_CLEAR_SIGHT"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_clair_clear_sight")
    end

    eoc_clair_remove_clear_sight = function(ctx)
    if H.has_effect(H.u(ctx), "effect_clair_clear_sight") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_clair_clear_sight"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_CLAIR_REMOVE_CLEAR_SIGHT"] = eoc_clair_remove_clear_sight

    COND["EOC_CLAIR_REMOVE_CRAFT_BONUS"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_clair_craft_bonus")
    end

    eoc_clair_remove_craft_bonus = function(ctx)
    if H.has_effect(H.u(ctx), "effect_clair_craft_bonus") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_clair_craft_bonus"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_clair_craft_bonus_blindness"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.lose_trait(H.u(ctx), "CLAIR_CRAFT_BONUS_01")
        H.lose_trait(H.u(ctx), "CLAIR_CRAFT_BONUS_02")
        H.lose_trait(H.u(ctx), "CLAIR_CRAFT_BONUS_03")
        H.lose_trait(H.u(ctx), "CLAIR_CRAFT_BONUS_04")
        H.lose_trait(H.u(ctx), "CLAIR_CRAFT_BONUS_05")
        H.lose_trait(H.u(ctx), "CLAIR_CRAFT_BONUS_06")
        return true
    end
    return false
    end
    EOC["EOC_CLAIR_REMOVE_CRAFT_BONUS"] = eoc_clair_remove_craft_bonus

    COND["EOC_CLAIR_REMOVE_DANGER_SENSE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_clair_premonition")
    end

    eoc_clair_remove_danger_sense = function(ctx)
    if H.has_effect(H.u(ctx), "effect_clair_premonition") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_clair_premonition"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_CLAIR_REMOVE_DANGER_SENSE"] = eoc_clair_remove_danger_sense

    COND["EOC_CLAIR_REMOVE_DODGE_POWER"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_clair_dodge")
    end

    eoc_clair_remove_dodge_power = function(ctx)
    if H.has_effect(H.u(ctx), "effect_clair_dodge") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_clair_dodge"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_CLAIR_REMOVE_DODGE_POWER"] = eoc_clair_remove_dodge_power

    COND["EOC_CLAIR_REMOVE_GROUP_TACTICS"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_clair_group_tactics_self")
    end

    eoc_clair_remove_group_tactics = function(ctx)
    if H.has_effect(H.u(ctx), "effect_clair_group_tactics_self") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_clair_group_tactics_self"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_CLAIR_REMOVE_GROUP_TACTICS"] = eoc_clair_remove_group_tactics

    COND["EOC_CLAIR_REMOVE_NIGHT_EYES"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_clair_night_eyes")
    end

    eoc_clair_remove_night_eyes = function(ctx)
    if H.has_effect(H.u(ctx), "effect_clair_night_eyes") then
        do local _eg = H.safe_id('effect', "effect_clair_night_eyes_1"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_clair_night_eyes_2"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_clair_night_eyes_3"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_clair_night_eyes_4"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_clair_night_eyes_5"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_clair_night_eyes_6"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_clair_night_eyes_7"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_clair_night_eyes_8"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        do local _eg = H.safe_id('effect', "effect_clair_night_eyes"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        return true
    end
    return false
    end
    EOC["EOC_CLAIR_REMOVE_NIGHT_EYES"] = eoc_clair_remove_night_eyes

    COND["EOC_CLAIR_REMOVE_RANGED_ENHANCE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_clair_ranged_enhance")
    end

    eoc_clair_remove_ranged_enhance = function(ctx)
    if H.has_effect(H.u(ctx), "effect_clair_ranged_enhance") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_clair_ranged_enhance"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_CLAIR_REMOVE_RANGED_ENHANCE"] = eoc_clair_remove_ranged_enhance

    COND["EOC_CLAIR_REMOVE_SEE_AURAS"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_clair_see_auras")
    end

    eoc_clair_remove_see_auras = function(ctx)
    if H.has_effect(H.u(ctx), "effect_clair_see_auras") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_clair_see_auras"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_CLAIR_REMOVE_SEE_AURAS"] = eoc_clair_remove_see_auras

    COND["EOC_CLAIR_REMOVE_SENSE_HOSTILE_CREATURES"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_clair_sense_hostile_creatures")
    end

    eoc_clair_remove_sense_hostile_creatures = function(ctx)
    if H.has_effect(H.u(ctx), "effect_clair_sense_hostile_creatures") then
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_clair_sense_hostile_creatures"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_CLAIR_REMOVE_SENSE_HOSTILE_CREATURES"] = eoc_clair_remove_sense_hostile_creatures

    COND["EOC_CLAIR_REMOVE_SPEED_READ"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_clair_speed_reader")
    end

    eoc_clair_remove_speed_read = function(ctx)
    if H.has_effect(H.u(ctx), "effect_clair_speed_reader") then
        services.messages.add(ctx:expand_text(services.translate("Your eyes ache a bit.  Maybe it's time to put the book down.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_MINUS_ONE", ctx, nil, nil, nil)
        do local _eg = H.safe_id('effect', "effect_clair_speed_reader"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end
    EOC["EOC_CLAIR_REMOVE_SPEED_READ"] = eoc_clair_remove_speed_read

    COND["EOC_CLAIR_SEE_AURAS_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_clair_see_auras")
    end

    EOC["EOC_CLAIR_SEE_AURAS_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_clair_see_auras") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 3)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "clair_see_auras"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "clair_see_auras") * 90) + 650) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "clair_see_auras") * 190) + 1130) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_CLAIR_SEE_AURAS_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_CLAIR_SENSE_HOSTILE_CREATURES_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_clair_sense_hostile_creatures")
    end

    EOC["EOC_CLAIR_SENSE_HOSTILE_CREATURES_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_clair_sense_hostile_creatures") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 5)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "clair_sense_hostile_creatures"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "clair_sense_hostile_creatures") * 45) + 120) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "clair_sense_hostile_creatures") * 75) + 490) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_CLAIR_SENSE_HOSTILE_CREATURES_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_CLAIR_SPEED_READING_DRAIN"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_clair_speed_reader")
    end

    EOC["EOC_CLAIR_SPEED_READING_DRAIN"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_clair_speed_reader") then
        H.set_var("actor", H.u(ctx), ctx, "latest_channeled_power_difficulty", 2)
        H.run_eoc("EOC_PSIONICS_GAIN_NETHER_ATTUNEMENT_2", ctx, nil, nil, nil)
        H.run_eoc("EOC_PSI_MAINTENANCE_CALORIE_COST_CALCULATOR", ctx, nil, nil, nil)
        do local _a, _sp = H.u(ctx), "clair_speed_reading"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = H._jm_psionic_power_experience_formula(ctx); local _val = ("+=" == '=') and _nxt or (("+=" == '+=') and (_cur + _nxt) or (("+=" == '-=') and (_cur - _nxt) or (("+=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
        H.run_eoc("EOC_POWER_MAINTENANCE_CONCENTRATION_CHECK", ctx, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "clair_speed_reading") * 372) + 720) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "clair_speed_reading") * 810) + 1400) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_CLAIR_SPEED_READING_DRAIN", nil) end end
        return true
    else
        return false
    end
    end

    COND["EOC_NETHER_EFFECT_CHECK_CLAIR_BLURRED_SIGHT"] = function(ctx)
        return ("CLAIRSENTIENT" == (H.var_str("context", nil, ctx, "school", ""))) and (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 55)
    end

    EOC["EOC_NETHER_EFFECT_CHECK_CLAIR_BLURRED_SIGHT"] = function(ctx)
    if ("CLAIRSENTIENT" == (H.var_str("context", nil, ctx, "school", ""))) and (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 55) then
        if services.random.native_probability(((((H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 95) * 1.5), 0, 90) + H.clamp_num(((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") - 155) * 2.5), 0, 300)) + H._jm_nether_attune_difficulty_scaler(ctx, H.var_num(H.u(ctx), "latest_channeled_power_difficulty"))) + 30) + H._jm_nether_attune_torrential_channeling_influence(ctx)), (1000)) then
            services.messages.add(ctx:expand_text(services.translate("As you unleash your powers, your vision blurs!")), "bad")
            H.eoc_add_effect(H.u(ctx), "effect_nether_attunement_clair_blurred_sight", (1200 * services.random.native_float((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2), (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") * 2))), nil, nil, nil)
        end
        return true
    else
        H.run_eoc("EOC_PSIONICS_NETHER_ATTUNEMENT_CONSEQUENCES", ctx, nil, nil, nil)
        return false
    end
    end

    COND["EOC_POWERS_IN_NETHER_CHECK_CLAIRSENTIENCE_2"] = function(ctx)
        return ((function() local fg = H.safe_id('json_flag', "MATRIX_CRYSTAL_CLAIRSENTIENCE"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)()) == true
    end

    eoc_powers_in_nether_check_clairsentience_2 = function(ctx)
    if (function() local fg = H.safe_id('json_flag', "MATRIX_CRYSTAL_CLAIRSENTIENCE"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)() then
        H.run_eoc("EOC_POWERS_IN_NETHER_HOLDING_MATRIX_CRYSTAL_WARNING", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWERS_IN_NETHER_LOCATION_CHECKER", ctx, nil, nil, nil)
        return true
    else
        H.run_eoc("EOC_POWERS_IN_NETHER_NOT_HOLDING_MATRIX_CRYSTAL_WARNING", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWERS_IN_NETHER_LOCATION_CHECKER", ctx, nil, nil, nil)
        return false
    end
    end
    EOC["EOC_POWERS_IN_NETHER_CHECK_CLAIRSENTIENCE_2"] = eoc_powers_in_nether_check_clairsentience_2

    COND["EOC_PSIONICS_CLAIRSENTIENT_CHANNELING_FAILURE"] = function(ctx)
        return ((H.char_has_trait(H.u(ctx), "CLAIRSENTIENT") == 1) and ("CLAIRSENTIENT" == (H.var_str("context", nil, ctx, "school", ""))) and (((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 200) and (not (services.proficiencies.has_id_text(H.u(ctx), "prof_contemplation_clairsentience").value == true))) or ((ctx:get_number("success") or 0) == H.global_var_num("false")) or H.test_eoc("EOC_CONDITION_CAUGHT_IN_NETHER_WEATHER", ctx)) and services.random.native_probability(((10 * math.max(1, ((((ctx:get_number("difficulty") or 0) - 1) - (H.char_skill(H.u(ctx), "metaphysics") / 2)) * 15))) + H.char_vitamin(H.u(ctx), "vitamin_psionic_drain")), (1000))) == true
    end

    EOC["EOC_PSIONICS_CLAIRSENTIENT_CHANNELING_FAILURE"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "CLAIRSENTIENT") == 1) and ("CLAIRSENTIENT" == (H.var_str("context", nil, ctx, "school", ""))) and (((H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") >= 200) and (not (services.proficiencies.has_id_text(H.u(ctx), "prof_contemplation_clairsentience").value == true))) or ((ctx:get_number("success") or 0) == H.global_var_num("false")) or H.test_eoc("EOC_CONDITION_CAUGHT_IN_NETHER_WEATHER", ctx)) and services.random.native_probability(((10 * math.max(1, ((((ctx:get_number("difficulty") or 0) - 1) - (H.char_skill(H.u(ctx), "metaphysics") / 2)) * 15))) + H.char_vitamin(H.u(ctx), "vitamin_psionic_drain")), (1000)) then
        services.messages.add(ctx:expand_text(services.translate("Your powers rage out of control!")), "bad")
        H.run_eoc("EOC_END_PSI_POWERS", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "psionic_overload", ((30 * (1 + (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2))) * services.random.native_float(1, (ctx:get_number("difficulty") or 0))), nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "blind_clair_overload", ((2 * (1 + (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2))) * services.random.native_float(1, (ctx:get_number("difficulty") or 0))), nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "deaf_clair_overload", ((2 * (1 + (H.char_vitamin(H.u(ctx), "vitamin_psionic_drain") / 2))) * services.random.native_float(1, (ctx:get_number("difficulty") or 0))), nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_CLAIR_ASTRAL_PROJECTION_NO_STAMINA_RETURN"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_clair_astral_projection")) and ((H.has_effect(H.u(ctx), "winded")) or ((((H.char_snap(H.u(ctx)) or {}).needs or {}).stamina or 0) == 0))
    end

    EOC["EOC_CLAIR_ASTRAL_PROJECTION_NO_STAMINA_RETURN"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_clair_astral_projection")) and ((H.has_effect(H.u(ctx), "winded")) or ((((H.char_snap(H.u(ctx)) or {}).needs or {}).stamina or 0) == 0)) then
        eoc_clair_astral_projection_deactivate(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_CLAIR_ASTRAL_PROJECTION_INITIATE"] = function(ctx)
        return not (((H.char_snap(H.u(ctx)) or {}).movement or {}).controlling_vehicle == true)
    end

    EOC["EOC_CLAIR_ASTRAL_PROJECTION_INITIATE"] = function(ctx)
    if not (((H.char_snap(H.u(ctx)) or {}).movement or {}).controlling_vehicle == true) then
        eoc_clair_astral_projection_initiate_post_vehicle_check(H.sub_ctx(ctx))
        return true
    else
        H.eoc_add_effect(H.u(ctx), "effect_no_nether_attunement_from_channel", 0, nil, nil, nil)
        services.messages.add(ctx:expand_text(services.translate("Trying to send your spirit out of your body while driving is dangerous at best and suicidal at worst.  You had better not do it.")), "mixed")
        return false
    end
    end

    EOC["EOC_CLAIR_RAD_SENSE"] = function(ctx)
    do
        local _choices, _targets = {}, {}
        do local _en = (E.cond["EOC_CLAIR_RAD_SENSE_SELF"] == nil or E.cond["EOC_CLAIR_RAD_SENSE_SELF"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(1), label = ctx:expand_text(services.translate("Check yourself")), description = ctx:expand_text(services.translate("Cast your subtle senses over yourself, seeing if you are contaminated with radiation.")), enabled = _en, hotkey = "1" }); _targets[tostring(1)] = "EOC_CLAIR_RAD_SENSE_SELF" end end
        do local _en = (E.cond["EOC_CLAIR_RAD_SENSE_OUTSIDE"] == nil or E.cond["EOC_CLAIR_RAD_SENSE_OUTSIDE"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(2), label = ctx:expand_text(services.translate("Check your surroundings")), description = ctx:expand_text(services.translate("Open your inner eye, searching your environment for dangerous radiation.")), enabled = _en, hotkey = "2" }); _targets[tostring(2)] = "EOC_CLAIR_RAD_SENSE_OUTSIDE" end end
        do local _en = (E.cond["EOC_MOM_NO_EFFECT"] == nil or E.cond["EOC_MOM_NO_EFFECT"](ctx) == true); if _en or (not false) then table.insert(_choices, { id = tostring(3), label = ctx:expand_text(services.translate("Nevermind")), description = ctx:expand_text(services.translate("Do nothing for now.")), enabled = _en, hotkey = "3" }); _targets[tostring(3)] = "EOC_MOM_NO_EFFECT" end end
        if #_choices > 0 then
            local _res = services.interaction.choose(_choices, { title = ctx:expand_text(services.translate("Select an option")), allow_cancel = false })
            if _res and _res.accepted and _res.id and _targets[_res.id] then
                H.run_eoc(_targets[_res.id], ctx)
            end
        end
    end
    return true
    end

    COND["EOC_CLAIR_RAD_SENSE_SELF_REPORT_5"] = function(ctx)
        return ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) >= 201) and ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) <= 500)
    end

    eoc_clair_rad_sense_self_report_5 = function(ctx)
    if ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) >= 201) and ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) <= 500) then
        ccb.presentation.notice(ctx:expand_text(services.translate("Turning your senses on yourself, you see a glow along your bones.  You had best seek treatment, and soon.")))
        return true
    else
        eoc_clair_rad_sense_self_report_6(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_CLAIR_RAD_SENSE_SELF_REPORT_5"] = eoc_clair_rad_sense_self_report_5

    COND["EOC_CLAIR_BETTER_SENSES_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_clair_better_senses"))
    end

    EOC["EOC_CLAIR_BETTER_SENSES_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_clair_better_senses")) then
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        services.messages.add(ctx:expand_text(services.translate("All of your senses are enhanced.")), "good")
        H.eoc_add_effect(H.u(ctx), "effect_clair_better_senses", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int((((H.char_spell_level(H.u(ctx), "clair_better_senses") + H.char_spell_level(H.u(ctx), "clair_better_senses_knack")) * 215) + 595) * H._jm_psionic_power_modifiers(ctx), (((H.char_spell_level(H.u(ctx), "clair_better_senses") + H.char_spell_level(H.u(ctx), "clair_better_senses_knack")) * 482) + 1264) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_CLAIR_BETTER_SENSES_DRAIN", nil) end end
        return true
    else
        eoc_clair_remove_better_senses(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_CLAIR_CLEAR_SIGHT_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_clair_clear_sight"))
    end

    EOC["EOC_CLAIR_CLEAR_SIGHT_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_clair_clear_sight")) then
        services.messages.add(ctx:expand_text(services.translate("Your senses sharpen and all distractions vanish.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_clair_clear_sight", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "clair_clear_sight") * 12) + 150) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "clair_clear_sight") * 25) + 450) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_CLAIR_CLEAR_SIGHT_DRAIN", nil) end end
        return true
    else
        eoc_clair_remove_clear_sight(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_CLAIR_CRAFT_BONUS_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_clair_craft_bonus"))
    end

    EOC["EOC_CLAIR_CRAFT_BONUS_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_clair_craft_bonus")) then
        services.messages.add(ctx:expand_text(services.translate("You can see how it all fits together, and how it *should* fit together.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        eoc_clair_craft_bonus_switcher(H.sub_ctx(ctx))
        H.eoc_add_effect(H.u(ctx), "effect_clair_craft_bonus", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "clair_craft_bonus") * 250) + 1215) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "clair_craft_bonus") * 600) + 2700) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_CLAIR_CRAFT_BONUS_DRAIN", nil) end end
        return true
    else
        eoc_clair_remove_craft_bonus(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_CLAIR_DANGER_SENSE_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_clair_premonition"))
    end

    EOC["EOC_CLAIR_DANGER_SENSE_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_clair_premonition")) then
        services.messages.add(ctx:expand_text(services.translate("You become preternaturally aware of possible dangers.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_clair_premonition", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int((((H.char_spell_level(H.u(ctx), "clair_danger_sense") + H.char_spell_level(H.u(ctx), "clair_danger_sense_knack")) * 303) + 1174) * H._jm_psionic_power_modifiers(ctx), (((H.char_spell_level(H.u(ctx), "clair_danger_sense") + H.char_spell_level(H.u(ctx), "clair_danger_sense_knack")) * 1002) + 2232) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_CLAIR_DANGER_SENSE_DRAIN", nil) end end
        return true
    else
        eoc_clair_remove_danger_sense(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_CLAIR_DODGE_POWER_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_clair_dodge"))
    end

    EOC["EOC_CLAIR_DODGE_POWER_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_clair_dodge")) then
        services.messages.add(ctx:expand_text(services.translate("You can see a premonition of your enemies' attacks like a ghostly image.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_clair_dodge", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "clair_dodge_power") * 9) + 120) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "clair_dodge_power") * 17) + 450) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_CLAIR_DODGE_POWER_DRAIN", nil) end end
        return true
    else
        eoc_clair_remove_dodge_power(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_CLAIR_GROUP_TACTICS_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_clair_group_tactics_self"))
    end

    EOC["EOC_CLAIR_GROUP_TACTICS_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_clair_group_tactics_self")) then
        services.messages.add(ctx:expand_text(services.translate("As the visions overtake you, you start involuntarily calling out warnings to your allies.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_clair_group_tactics_self", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "clair_group_tactics") * 9) + 60) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "clair_group_tactics") * 23) + 180) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_CLAIR_GROUP_TACTICS_DRAIN", nil) end end
        return true
    else
        eoc_clair_remove_group_tactics(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_CLAIR_NIGHT_EYES_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_clair_night_eyes"))
    end

    EOC["EOC_CLAIR_NIGHT_EYES_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_clair_night_eyes")) then
        services.messages.add(ctx:expand_text(services.translate("You open your senses to the world.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_clair_night_eyes", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "clair_night_vision") * 150) + 290) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "clair_night_vision") * 270) + 980) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_CLAIR_NIGHT_EYES_DRAIN", nil) end end
        return true
    else
        eoc_clair_remove_night_eyes(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_CLAIR_RANGED_ENHANCE_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_clair_ranged_enhance"))
    end

    EOC["EOC_CLAIR_RANGED_ENHANCE_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_clair_ranged_enhance")) then
        services.messages.add(ctx:expand_text(services.translate("Distances seem to narrow and your enemies' movements seem to slow as their vulnerabilities are laid bare.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_clair_ranged_enhance", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "clair_ranged_enhance") * 8) + 210) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "clair_ranged_enhance") * 25) + 640) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_CLAIR_RANGED_ENHANCE_DRAIN", nil) end end
        return true
    else
        eoc_clair_remove_ranged_enhance(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_CLAIR_SEE_AURAS_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_clair_see_auras"))
    end

    EOC["EOC_CLAIR_SEE_AURAS_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_clair_see_auras")) then
        services.messages.add(ctx:expand_text(services.translate("Swirling colors coalesce around others' bodies")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_clair_see_auras", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "clair_see_auras") * 90) + 650) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "clair_see_auras") * 190) + 1130) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_CLAIR_SEE_AURAS_DRAIN", nil) end end
        return true
    else
        eoc_clair_remove_see_auras(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_CLAIR_SENSE_HOSTILE_CREATURES_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_clair_sense_hostile_creatures"))
    end

    EOC["EOC_CLAIR_SENSE_HOSTILE_CREATURES_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_clair_sense_hostile_creatures")) then
        services.messages.add(ctx:expand_text(services.translate("You open your senses to the dangers of the world.")), "good")
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        H.eoc_add_effect(H.u(ctx), "effect_clair_sense_hostile_creatures", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "clair_sense_hostile_creatures") * 45) + 120) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "clair_sense_hostile_creatures") * 75) + 490) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_CLAIR_SENSE_HOSTILE_CREATURES_DRAIN", nil) end end
        return true
    else
        eoc_clair_remove_sense_hostile_creatures(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_CLAIR_SPEED_READING_INITIATE"] = function(ctx)
        return not (H.has_effect(H.u(ctx), "effect_clair_speed_reader"))
    end

    EOC["EOC_CLAIR_SPEED_READING_INITIATE"] = function(ctx)
    if not (H.has_effect(H.u(ctx), "effect_clair_speed_reader")) then
        H.run_eoc("EOC_POWER_MAINTENANCE_PLUS_ONE", ctx, nil, nil, nil)
        services.messages.add(ctx:expand_text(services.translate("You feel like sitting down with a good book.")), "good")
        H.eoc_add_effect(H.u(ctx), "effect_clair_speed_reader", -1, nil, nil, nil)
        do local _t = math.max(1, H.rand_int(((H.char_spell_level(H.u(ctx), "clair_speed_reading") * 372) + 7200) * H._jm_psionic_power_modifiers(ctx), ((H.char_spell_level(H.u(ctx), "clair_speed_reading") * 810) + 1400) * H._jm_psionic_power_modifiers(ctx))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_CLAIR_SPEED_READING_DRAIN", nil) end end
        return true
    else
        eoc_clair_remove_speed_read(H.sub_ctx(ctx))
        return false
    end
    end

    COND["EOC_POWERS_IN_NETHER_CHECK_CLAIRSENTIENCE"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "CLAIRSENTIENT") == 1) and ("CLAIRSENTIENT" == (H.var_str("context", nil, ctx, "school", ""))) and (H.test_eoc("EOC_CONDITION_NEAR_NETHER_RELATED_LOCATION", ctx) or H.test_eoc("EOC_CONDITION_YOU_ARE_IN_NETHER_LOCATION", ctx))
    end

    EOC["EOC_POWERS_IN_NETHER_CHECK_CLAIRSENTIENCE"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "CLAIRSENTIENT") == 1) and ("CLAIRSENTIENT" == (H.var_str("context", nil, ctx, "school", ""))) and (H.test_eoc("EOC_CONDITION_NEAR_NETHER_RELATED_LOCATION", ctx) or H.test_eoc("EOC_CONDITION_YOU_ARE_IN_NETHER_LOCATION", ctx)) then
        eoc_powers_in_nether_check_clairsentience_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_CLAIR_RAD_SENSE_SELF_REPORT_4"] = function(ctx)
        return ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) >= 101) and ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) <= 200)
    end

    eoc_clair_rad_sense_self_report_4 = function(ctx)
    if ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) >= 101) and ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) <= 200) then
        services.messages.add(ctx:expand_text(services.translate("Turning your senses on yourself, you see a faint glow spreading outward from your core to your limbs.  You're getting closer to dangerous levels--you should deal with it before it gets worse.")), "bad")
        return true
    else
        eoc_clair_rad_sense_self_report_5(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_CLAIR_RAD_SENSE_SELF_REPORT_4"] = eoc_clair_rad_sense_self_report_4

    COND["EOC_CLAIR_RAD_SENSE_SELF_REPORT_3"] = function(ctx)
        return ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) >= 51) and ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) <= 100)
    end

    eoc_clair_rad_sense_self_report_3 = function(ctx)
    if ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) >= 51) and ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) <= 100) then
        services.messages.add(ctx:expand_text(services.translate("Turning your senses on yourself, you see a dull glow along your core.  Your radiation is climbing, though it's still not in the danger zone.")), "bad")
        return true
    else
        eoc_clair_rad_sense_self_report_4(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_CLAIR_RAD_SENSE_SELF_REPORT_3"] = eoc_clair_rad_sense_self_report_3

    COND["EOC_CLAIR_RAD_SENSE_SELF_REPORT_2"] = function(ctx)
        return ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) > 0) and ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) <= 50)
    end

    eoc_clair_rad_sense_self_report_2 = function(ctx)
    if ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) > 0) and ((((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) <= 50) then
        services.messages.add(ctx:expand_text(services.translate("Turning your senses on yourself, you see a few dull glimmers, hidden deep in your flesh.  The damage is minimal for now, but you had best not let it fester.")), "mixed")
        return true
    else
        eoc_clair_rad_sense_self_report_3(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_CLAIR_RAD_SENSE_SELF_REPORT_2"] = eoc_clair_rad_sense_self_report_2

    COND["EOC_CLAIR_RAD_SENSE_SELF_REPORT"] = function(ctx)
        return (((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) <= 0
    end

    EOC["EOC_CLAIR_RAD_SENSE_SELF_REPORT"] = function(ctx)
    if (((services.needs.get(H.u(ctx)) or {}).value or {}).radiation or 0) <= 0 then
        services.messages.add(ctx:expand_text(services.translate("Turning your senses on yourself, you see none of the insidious glow typical of radiation.  You are in the clear, for now.")), "good")
        return true
    else
        eoc_clair_rad_sense_self_report_2(H.sub_ctx(ctx))
        return false
    end
    end

end
