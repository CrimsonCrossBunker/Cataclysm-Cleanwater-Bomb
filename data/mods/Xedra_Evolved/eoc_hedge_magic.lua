-- Domain EOC handlers: Xedra_Evolved / eoc_hedge_magic
local ccb = require("ccb")
local services = ccb.services
return function(E, H)
    local EOC = E.run
    local COND = E.cond
    local eoc_hedge_astral_projection_deactivate
    local eoc_hedge_astral_projection_weariness_application
    local eoc_hedge_chicken_sacrifice_make_rain_caster
    local eoc_hedge_magic_remove_attack_effects
    local eoc_hedge_magic_remove_movement_effects
    local eoc_hedge_make_plants_grow_2
    local eoc_hedge_walk_on_water_continuance_2
    local eoc_minimum_time_asleep
    local eoc_sleep_shield_sevenoclock_2
    local eoc_succesful_roll_remainder_alchemy
    local eoc_eggsac_mantain_or_remove_switch
    local eoc_sleep_shield_sevenoclock
    local eoc_alchemy1
    local eoc_alchemy2
    local eoc_alchemy3
    local eoc_alchemy3_cold_iron
    local eoc_alchemy4
    local eoc_alchemy5

    COND["EOC_ARVORE_SEED_BEARER_SWITCH_EFFECTS"] = function(ctx)
        return ("effect_arvore_seedbearer_cooldown" == (H.var_str("context", nil, ctx, "effect", "")))
    end

    EOC["EOC_ARVORE_SEED_BEARER_SWITCH_EFFECTS"] = function(ctx)
    if "effect_arvore_seedbearer_cooldown" == (H.var_str("context", nil, ctx, "effect", "")) then
        if services.time_snapshot().season_id == string.lower("winter") then
            do local _t = math.max(1, 86400); if services.characters then ccb.tasks.after(_t, "eoc:EOC_ARVORE_SEED_BEARER_SWITCH_EFFECTS_WINTER", nil) end end
        else
            H.eoc_add_effect(H.u(ctx), "effect_arvore_seedbearer_available", -1, nil, nil, nil)
        end
        return true
    end
    return false
    end

    COND["EOC_GIVE_NIGHTMARES"] = function(ctx)
        return (not (H.has_effect(H.u(ctx), "effect_hedge_no_nightmares"))) and (H.has_effect(H.u(ctx), "nightmares")) and (H.global_var_num("dream_counter") == 0)
    end

    EOC["EOC_GIVE_NIGHTMARES"] = function(ctx)
    if (not (H.has_effect(H.u(ctx), "effect_hedge_no_nightmares"))) and (H.has_effect(H.u(ctx), "nightmares")) and (H.global_var_num("dream_counter") == 0) then
        services.messages.add((services.snippets.native_random("nightmares") or ''), "bad")
        do local _g = H.safe_id('morale', "morale_nightmare"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, math.floor(services.random.native_int(-30, -15)), -30, { duration = services.time.duration(1, 'hour'), decay_start = services.time.duration(30, 'minutes') }) end end
        H.set_var("global", nil, ctx, "dream_counter", 1)
        do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_RESET_DREAM_COUNTER", nil) end end
        return true
    end
    return false
    end

    COND["EOC_HEDGE_ACTIVITY_LEVEL_BREAKS_INCREASE_HEALING_RATE"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_hedge_increase_healing_rate")) and (H.char_val_extra(H.u(ctx), "activity_level") >= 3)
    end

    EOC["EOC_HEDGE_ACTIVITY_LEVEL_BREAKS_INCREASE_HEALING_RATE"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_hedge_increase_healing_rate")) and (H.char_val_extra(H.u(ctx), "activity_level") >= 3) then
        do local _eg = H.safe_id('effect', "effect_hedge_increase_healing_rate"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    COND["EOC_HEDGE_ACTIVITY_TYPE_BREAKS_INCREASE_HEALING_RATE"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_hedge_increase_healing_rate")) and (("ACT_MULTIPLE_MINE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PICKAXE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CHURN" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_CONSTRUCTION" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MOP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_MOP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_VEHICLE_DECONSTRUCTION" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_CHOP_PLANKS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_CHOP_TREES" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PULP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BUILD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FERTILIZE_PLOT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CLEAR_RUBBLE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HACKSAW" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PRYING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CHOP_TREE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CHOP_LOGS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CHOP_PLANKS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_JACKHAMMER" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_WORKOUT_HARD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_WORKOUT_ACTIVE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_WORKOUT_MODERATE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_JACKHAMMER" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_TIDY_UP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_VEHICLE_REPAIR" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_DISASSEMBLE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_DIS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_BUTCHER" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BUTCHER" == (H.var_str("context", nil, ctx, "activity", ""))))
    end

    EOC["EOC_HEDGE_ACTIVITY_TYPE_BREAKS_INCREASE_HEALING_RATE"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_hedge_increase_healing_rate")) and (("ACT_MULTIPLE_MINE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PICKAXE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CHURN" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_CONSTRUCTION" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MOP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_MOP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_VEHICLE_DECONSTRUCTION" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_CHOP_PLANKS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_CHOP_TREES" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PULP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BUILD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_FERTILIZE_PLOT" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CLEAR_RUBBLE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_HACKSAW" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_PRYING" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CHOP_TREE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CHOP_LOGS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_CHOP_PLANKS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_JACKHAMMER" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_WORKOUT_HARD" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_WORKOUT_ACTIVE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_WORKOUT_MODERATE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_JACKHAMMER" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_TIDY_UP" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_VEHICLE_REPAIR" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_DISASSEMBLE" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_DIS" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_MULTIPLE_BUTCHER" == (H.var_str("context", nil, ctx, "activity", ""))) or ("ACT_BUTCHER" == (H.var_str("context", nil, ctx, "activity", "")))) then
        do local _eg = H.safe_id('effect', "effect_hedge_increase_healing_rate"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    eoc_hedge_astral_projection_deactivate = function(ctx)
    do local g = H.safe_id('item', "item_hedge_astral_projection_cord"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
    do local _eg = H.safe_id('effect', "effect_hedge_astral_projection"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    do local _eg = H.safe_id('effect', "incorporeal"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    H.lose_trait(H.u(ctx), "ASTRAL_PROJECTION_APPEARANCE")
    local _a91 = H.u(ctx)
    local _sn92 = "hedge_astral_projection_return"
    local _sg93 = (_sn92 ~= "") and H.safe_id("spell", _sn92) or nil
    if _a91 and _sg93 then services.spells.set_level(_a91, _sg93, -1) end
    H.teleport_to_var(ctx, "actor", H.u(ctx), "hedge_astral_projection_original_location")
    H.eoc_map_run_item_eocs(H.u(ctx), ctx, "all", nil, 0, 0, nil, { { id = "body_astral_projection" } }, { "EOC_HEDGE_ASTRAL_PROJECTION_DEACTIVATE_REMOVE_BODY" })
    return true
    end
    EOC["EOC_HEDGE_ASTRAL_PROJECTION_DEACTIVATE"] = eoc_hedge_astral_projection_deactivate

    EOC["EOC_HEDGE_ASTRAL_PROJECTION_DEACTIVATE_REMOVE_BODY"] = function(ctx)
    do local t = H.npc(ctx); if t then local cs = H.creature_snap(t); if cs and cs.kind == 'monster' then services.monsters.die(t) else services.characters.die(t) end end end
    return true
    end

    COND["EOC_HEDGE_ASTRAL_PROJECTION_WEARINESS_APPLICATION"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_hedge_astral_projection")
    end

    eoc_hedge_astral_projection_weariness_application = function(ctx)
    if H.has_effect(H.u(ctx), "effect_hedge_astral_projection") then
        H.set_var("context", nil, ctx, "calorie_amount", services.random.native_int(0, H.round_half_away(8)))
        do local _a = H.u(ctx); if _a then if "-=" == '=' then services.needs.set_calories(_a, math.floor((ctx:get_number("calorie_amount") or 0) + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = (ctx:get_number("calorie_amount") or 0); local _d = ("-=" == '+=') and _nxt or (("-=" == '-=') and -_nxt or (("-=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), false) end end end
        do local _a = H.u(ctx); if _a then if "+=" == '=' then services.needs.set_calories(_a, math.floor((ctx:get_number("calorie_amount") or 0) + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = (ctx:get_number("calorie_amount") or 0); local _d = ("+=" == '+=') and _nxt or (("+=" == '-=') and -_nxt or (("+=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), ((H.global_var_num("true")) ~= 0)) end end end
        return true
    end
    return false
    end
    EOC["EOC_HEDGE_ASTRAL_PROJECTION_WEARINESS_APPLICATION"] = eoc_hedge_astral_projection_weariness_application

    COND["EOC_HEDGE_ASTRAL_PROJECTION_WEARINESS_ON_MOVE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_hedge_astral_projection")
    end

    EOC["EOC_HEDGE_ASTRAL_PROJECTION_WEARINESS_ON_MOVE"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_hedge_astral_projection") then
        H.set_var("context", nil, ctx, "calorie_amount", services.random.native_int(0, H.round_half_away(8)))
        do local _a = H.u(ctx); if _a then if "-=" == '=' then services.needs.set_calories(_a, math.floor((ctx:get_number("calorie_amount") or 0) + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = (ctx:get_number("calorie_amount") or 0); local _d = ("-=" == '+=') and _nxt or (("-=" == '-=') and -_nxt or (("-=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), false) end end end
        do local _a = H.u(ctx); if _a then if "+=" == '=' then services.needs.set_calories(_a, math.floor((ctx:get_number("calorie_amount") or 0) + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = (ctx:get_number("calorie_amount") or 0); local _d = ("+=" == '+=') and _nxt or (("+=" == '-=') and -_nxt or (("+=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), ((H.global_var_num("true")) ~= 0)) end end end
        return true
    end
    return false
    end

    COND["EOC_HEDGE_BLESSED_WEAPON_LOSE_CHARM"] = function(ctx)
        return ((function() local fg = H.safe_id('json_flag', "HEDGE_ENCHANTED"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)()) == true
    end

    EOC["EOC_HEDGE_BLESSED_WEAPON_LOSE_CHARM"] = function(ctx)
    if (function() local fg = H.safe_id('json_flag', "HEDGE_ENCHANTED"); return H.u(ctx) ~= nil and fg ~= nil and services.inventory.wielded_matches(H.u(ctx), fg).value == true end)() then
        H.eoc_run_inv_eocs(H.u(ctx), ctx, "random", nil, { { wielded_only = true } }, { "EOC_HEDGE_BLESS_STEEL_WEAPON_ATTACKS_CHECK_DAMAGE" }, {  })
        return true
    end
    return false
    end

    EOC["EOC_HEDGE_BLESS_STEEL_WEAPON"] = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "random", nil, { { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true }, { wielded_only = true } }, { "EOC_HEDGE_BLESS_STEEL_WEAPON_EFFECT" }, {  })
    return true
    end

    COND["EOC_HEDGE_BLESS_STEEL_WEAPON_ATTACKS_CHECK_DAMAGE"] = function(ctx)
        return H.char_hp(H.npc(ctx), "ALL", false) < (H.char_hp(H.npc(ctx), "bp_null", true) * 0.9)
    end

    EOC["EOC_HEDGE_BLESS_STEEL_WEAPON_ATTACKS_CHECK_DAMAGE"] = function(ctx)
    if H.char_hp(H.npc(ctx), "ALL", false) < (H.char_hp(H.npc(ctx), "bp_null", true) * 0.9) then
        do local _g = H.safe_id('json_flag', "BLESSED_WEAPON"); if H.npc(ctx) and _g then services.items.set_flag(H.npc(ctx), _g, false) end end
        do local _g = H.safe_id('json_flag', "HEDGE_ENCHANTED"); if H.npc(ctx) and _g then services.items.set_flag(H.npc(ctx), _g, false) end end
        services.messages.add(ctx:expand_text(services.translate("You no longer feel a sense of purity from your weapon")), "bad")
        return true
    end
    return false
    end

    EOC["EOC_HEDGE_BLESS_STEEL_WEAPON_EFFECT"] = function(ctx)
    do local _g = H.safe_id('json_flag', "BLESSED_WEAPON"); if H.npc(ctx) and _g then services.items.set_flag(H.npc(ctx), _g, true) end end
    do local _g = H.safe_id('json_flag', "HEDGE_ENCHANTED"); if H.npc(ctx) and _g then services.items.set_flag(H.npc(ctx), _g, true) end end
    services.messages.add(ctx:expand_text(services.translate("You pass the weapon through the candleflame after rubbing the mixture of salt and herbs on it while slowly reciting the words of the charm, and when you have finished you feel a sense of surety while holding it")), "good")
    return true
    end

    eoc_hedge_chicken_sacrifice_make_rain_caster = function(ctx)
    do local _eg = H.safe_id('effect', "effect_controlling_weather"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    services.messages.add(ctx:expand_text(services.translate("With a quick cut, you slice the chicken's throat and, as you gut it and fill the corpse with the herbs, honey, and milk, you recite the names of the angels seven times.")), "good")
    H.set_var("actor", H.u(ctx), ctx, "weather_change_limit", 3)
    H.set_var("actor", H.u(ctx), ctx, "weather_stage_up_lower_bound", 120)
    H.set_var("actor", H.u(ctx), ctx, "weather_stage_up_upper_bound", 480)
    H.eoc_add_effect(H.u(ctx), "effect_controlling_weather_rains", 21600, nil, nil, nil)
    H.eoc_add_effect(H.u(ctx), "effect_controlling_weather", services.random.native_float(1800, 10800), nil, nil, nil)
    do local _t = math.max(1, H.rand_int(H.var_num(H.u(ctx), "weather_stage_up_lower_bound"), H.var_num(H.u(ctx), "weather_stage_up_upper_bound"))); if services.characters then ccb.tasks.after(_t, "eoc:EOC_WEATHER_CONTROL_INITIATE", nil) end end
    return true
    end
    EOC["EOC_HEDGE_CHICKEN_SACRIFICE_MAKE_RAIN_CASTER"] = eoc_hedge_chicken_sacrifice_make_rain_caster

    EOC["EOC_HEDGE_CLAIRVOYANCE_CONE"] = function(ctx)
    H.eoc_add_effect(H.u(ctx), "bleed", 300, "head", 1, nil)
    H.set_char_hp(H.u(ctx), "head", 1, "-=")
    H.eoc_cast_spell(H.u(ctx), "hedge_clairvoyance_cone_real", false, { targeted = true })
    return true
    end

    COND["EOC_HEDGE_HIDE_IN_FOREST"] = function(ctx)
        return ((((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (H.char_at_om_location(H.u(ctx), "forest_thick") or H.char_at_om_location(H.u(ctx), "forest"))) == true
    end

    EOC["EOC_HEDGE_HIDE_IN_FOREST"] = function(ctx)
    if (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (H.char_at_om_location(H.u(ctx), "forest_thick") or H.char_at_om_location(H.u(ctx), "forest")) then
        do local _g = H.safe_id('mutation', "HEDGE_FOREST_BUSH_SHAPE"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("Without being in a forest, the charm has no effect.")), "neutral")
        return false
    end
    end

    EOC["EOC_HEDGE_LIGHT_FIRE"] = function(ctx)
    H.eoc_spawn_item(H.u(ctx), "hedge_fire_starter", 1, false, false, nil)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "random", nil, { { id = "hedge_fire_starter" } }, { "EOC_HEDGE_LIGHT_FIRE_ACTIVATE" }, {  })
    do local g = H.safe_id('item', "hedge_fire_starter"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
    return true
    end

    EOC["EOC_HEDGE_LIGHT_FIRE_ACTIVATE"] = function(ctx)
    do local _p = (H.creature_snap(H.u(ctx)) or {}).position; if H.npc(ctx) and H.u(ctx) and _p then services.items.activate(H.npc(ctx), H.u(ctx), "firestarter", { target = _p }) end end
    return true
    end

    EOC["EOC_HEDGE_MAGIC_LOSE_EFFECTS_ON_SLEEP"] = function(ctx)
    do local _eg = H.safe_id('effect', "effect_hedge_protect_the_mind"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    return true
    end

    COND["EOC_HEDGE_MAGIC_MELEE_EOC_CONDITIONS"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "HEDGE_FOREST_BUSH_SHAPE") == 1) or H.char_has_item(H.u(ctx), "item_hedge_witchlight") or (H.has_effect(H.u(ctx), "effect_invisibility_magic_square"))
    end

    EOC["EOC_HEDGE_MAGIC_MELEE_EOC_CONDITIONS"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "HEDGE_FOREST_BUSH_SHAPE") == 1) or H.char_has_item(H.u(ctx), "item_hedge_witchlight") or (H.has_effect(H.u(ctx), "effect_invisibility_magic_square")) then
        return true
    end
    return false
    end

    COND["EOC_HEDGE_MAGIC_RANGED_EOC_CONDITIONS"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "HEDGE_FOREST_BUSH_SHAPE") == 1) or H.char_has_item(H.u(ctx), "item_hedge_witchlight") or (H.has_effect(H.u(ctx), "effect_invisibility_magic_square"))
    end

    EOC["EOC_HEDGE_MAGIC_RANGED_EOC_CONDITIONS"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "HEDGE_FOREST_BUSH_SHAPE") == 1) or H.char_has_item(H.u(ctx), "item_hedge_witchlight") or (H.has_effect(H.u(ctx), "effect_invisibility_magic_square")) then
        return true
    end
    return false
    end

    eoc_hedge_magic_remove_attack_effects = function(ctx)
    do local g = H.safe_id('item', "item_hedge_witchlight"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
    H.lose_trait(H.u(ctx), "HEDGE_FOREST_BUSH_SHAPE")
    do local _eg = H.safe_id('effect', "effect_invisibility_magic_square"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    return true
    end
    EOC["EOC_HEDGE_MAGIC_REMOVE_ATTACK_EFFECTS"] = eoc_hedge_magic_remove_attack_effects

    eoc_hedge_magic_remove_movement_effects = function(ctx)
    H.lose_trait(H.u(ctx), "HEDGE_FOREST_BUSH_SHAPE")
    do local _eg = H.safe_id('effect', "effect_hedge_no_nightmares"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
    return true
    end
    EOC["EOC_HEDGE_MAGIC_REMOVE_MOVEMENT_EFFECTS"] = eoc_hedge_magic_remove_movement_effects

    COND["EOC_HEDGE_MAKE_PLANTS_GROW_2"] = function(ctx)
        return (((services.turn() % 86400) / 3600) > 11) and (((services.turn() % 86400) / 3600) < 13)
    end

    eoc_hedge_make_plants_grow_2 = function(ctx)
    if (((services.turn() % 86400) / 3600) > 11) and (((services.turn() % 86400) / 3600) < 13) then
        H.eoc_cast_spell(H.u(ctx), "hedge_make_plants_grow_real", false, nil)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You must complete the charm within one hour of noon for it to be effective.")), "bad")
        return false
    end
    end
    EOC["EOC_HEDGE_MAKE_PLANTS_GROW_2"] = eoc_hedge_make_plants_grow_2

    COND["EOC_HEDGE_PREVENT_WILD_ANIMAL_ATTACKS"] = function(ctx)
        return (ctx:has_speaker()) == true
    end

    EOC["EOC_HEDGE_PREVENT_WILD_ANIMAL_ATTACKS"] = function(ctx)
    if ctx:has_speaker() then
        H.set_char_val_extra(H.u(ctx), "morale", 50, "-=")
        H.set_char_val_extra(H.u(ctx), "anger", 50, "-=")
        H.eoc_add_effect(H.u(ctx), "effect_hedge_prevent_wild_animal_attacks", services.random.native_float(300, 900), nil, nil, nil)
        return true
    end
    return false
    end

    COND["EOC_HEDGE_PREVENT_WILD_ANIMAL_ATTACKS_EXPLOIT_PREVENTER"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_hedge_prevent_wild_animal_attacks")
    end

    EOC["EOC_HEDGE_PREVENT_WILD_ANIMAL_ATTACKS_EXPLOIT_PREVENTER"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_hedge_prevent_wild_animal_attacks") then
        H.set_char_val_extra(H.u(ctx), "anger", 100, "+=")
        do local _eg = H.safe_id('effect', "effect_hedge_prevent_wild_animal_attacks"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    COND["EOC_HEDGE_PROTECT_THE_MIND_FROM_PSYCHIC_ASSAULT"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_hedge_protect_the_mind")) and ((((H.char_snap(H.u(ctx)) or {}).creature or {}).pain or 0) >= 30)
    end

    EOC["EOC_HEDGE_PROTECT_THE_MIND_FROM_PSYCHIC_ASSAULT"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_hedge_protect_the_mind")) and ((((H.char_snap(H.u(ctx)) or {}).creature or {}).pain or 0) >= 30) then
        do local _eg = H.safe_id('effect', "effect_hedge_protect_the_mind"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        services.messages.add(ctx:expand_text(services.translate("Your mental defenses break under the pain!")), "bad")
        return true
    end
    return false
    end

    COND["EOC_HEDGE_SCARE_SHABRIRI"] = function(ctx)
        return H.u(ctx) ~= nil and (H.safe_id('species', "SHABRIRI") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "SHABRIRI")).value == true)
    end

    EOC["EOC_HEDGE_SCARE_SHABRIRI"] = function(ctx)
    if H.u(ctx) ~= nil and (H.safe_id('species', "SHABRIRI") ~= nil and services.creatures.has_species(H.u(ctx), H.safe_id('species', "SHABRIRI")).value == true) then
        H.set_char_val_extra(H.u(ctx), "morale", 200, "-=")
        H.set_char_val_extra(H.u(ctx), "anger", 200, "-=")
        return true
    end
    return false
    end

    COND["EOC_HEDGE_STUNNING_SPELL"] = function(ctx)
        return ((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true
    end

    EOC["EOC_HEDGE_STUNNING_SPELL"] = function(ctx)
    if ((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true then
        H.eoc_cast_spell(H.u(ctx), "hedge_stunning_spell_real", false, { targeted = true })
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You must be outside to use the charm.")), "bad")
        return false
    end
    end

    EOC["EOC_HEDGE_TURN_INTO_BEAR_REMOVE_ITEM"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("Your nonexistence arms somehow remove the mantle and return to your old shape.")), "neutral")
    H.lose_trait(H.u(ctx), "TURN_INTO_BEAR_TRAITS")
    do
        local switch_val = H.var_num(H.u(ctx), "preshift_size")
        if switch_val == 1 then
            do local _a = H.u(ctx); if _a then if "/=" == '=' then services.needs.set_calories(_a, math.floor(12 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 12; local _d = ("/=" == '+=') and _nxt or (("/=" == '-=') and -_nxt or (("/=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), ((H.global_var_num("true")) ~= 0)) end end end
        elseif switch_val == 2 then
            do local _a = H.u(ctx); if _a then if "/=" == '=' then services.needs.set_calories(_a, math.floor(6 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 6; local _d = ("/=" == '+=') and _nxt or (("/=" == '-=') and -_nxt or (("/=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), ((H.global_var_num("true")) ~= 0)) end end end
        elseif switch_val == 3 then
            do local _a = H.u(ctx); if _a then if "/=" == '=' then services.needs.set_calories(_a, math.floor(2 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 2; local _d = ("/=" == '+=') and _nxt or (("/=" == '-=') and -_nxt or (("/=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), ((H.global_var_num("true")) ~= 0)) end end end
        elseif switch_val == 4 then
            do local _a = H.u(ctx); if _a then if "/=" == '=' then services.needs.set_calories(_a, math.floor(1.5 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 1.5; local _d = ("/=" == '+=') and _nxt or (("/=" == '-=') and -_nxt or (("/=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), ((H.global_var_num("true")) ~= 0)) end end end
        elseif switch_val == 5 then
        end
    end
    H.consume_item(H.u(ctx), "item_hedge_turn_into_bear", 1, 0)
    H.eoc_spawn_item(H.u(ctx), "item_hedge_turn_into_bear_off", 1, false, false, nil)
    return true
    end

    COND["EOC_HEDGE_TURN_INTO_BEAR_SIDE_EFFECTS_CURE_FAST"] = function(ctx)
        return (not (H.u(ctx) ~= nil and H.safe_id('json_flag', "SKINCHANGED") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "SKINCHANGED")).value == true)) and (H.has_effect(H.u(ctx), "effect_skinchanged_penalties"))
    end

    EOC["EOC_HEDGE_TURN_INTO_BEAR_SIDE_EFFECTS_CURE_FAST"] = function(ctx)
    if (not (H.u(ctx) ~= nil and H.safe_id('json_flag', "SKINCHANGED") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "SKINCHANGED")).value == true)) and (H.has_effect(H.u(ctx), "effect_skinchanged_penalties")) then
        H.set_var("actor", H.u(ctx), ctx, "skinchanged_penalty", H.creature_effect_intensity(H.u(ctx), "effect_skinchanged_penalties"))
        do local _eg = H.safe_id('effect', "effect_skinchanged_penalties"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        H.eoc_add_effect(H.u(ctx), "effect_skinchanged_penalties", 3600, nil, (H.var_num(H.u(ctx), "skinchanged_penalty") - 1), nil)
        if ((((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0) >= 4) and (H.has_effect(H.u(ctx), "effect_skinchanged_animalistic_mind")) then
            do local _eg = H.safe_id('effect', "effect_skinchanged_animalistic_mind"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
            services.messages.add(ctx:expand_text(services.translate("You remember your childhood.  The sound of your mother's voice.  You are not a wild beast!")), "good")
        end
        do local _t = math.max(1, H.rand_int(900, 2700)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_HEDGE_TURN_INTO_BEAR_SIDE_EFFECTS_CURE_FAST", nil) end end
        return true
    end
    return false
    end

    EOC["EOC_HEDGE_TURN_INTO_BEAR_SPAWN_ITEM"] = function(ctx)
    H.eoc_spawn_item(H.u(ctx), "item_hedge_turn_into_bear", 1, false, false, nil)
    return true
    end

    EOC["EOC_HEDGE_TURN_INTO_BEAR_UNWEAR_ITEM_FOLLOWUP"] = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "random", nil, { { id = "item_hedge_turn_into_bear" } }, { "EOC_HEDGE_TURN_INTO_BEAR_UNWEAR_ITEM_FOLLOWUP_2" }, {  })
    return true
    end

    EOC["EOC_HEDGE_TURN_INTO_BEAR_UNWEAR_ITEM_FOLLOWUP_2"] = function(ctx)
    H.consume_item(H.u(ctx), "item_hedge_turn_into_bear", 1, 0)
    H.eoc_spawn_item(H.u(ctx), "item_hedge_turn_into_bear_off", 1, false, false, nil)
    return true
    end

    EOC["EOC_HEDGE_TURN_INTO_BEAR_WEAR_ITEM_INTANGIBLE"] = function(ctx)
    do local _g = H.safe_id('json_flag', "SEMITANGIBLE"); if H.npc(ctx) and _g then services.items.set_flag(H.npc(ctx), _g, true) end end
    return true
    end

    EOC["EOC_HEDGE_TURN_INTO_BEAR_WEAR_ITEM_REMOVABLE"] = function(ctx)
    do local _g = H.safe_id('json_flag', "NO_TAKEOFF"); if H.npc(ctx) and _g then services.items.set_flag(H.npc(ctx), _g, false) end end
    do local _g = H.safe_id('json_flag', "SHAPESHIFTED_ARMOR"); if H.npc(ctx) and _g then services.items.set_flag(H.npc(ctx), _g, false) end end
    return true
    end

    COND["EOC_HEDGE_WALK_ON_WATER"] = function(ctx)
        return ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "SWIMMABLE"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "SWIMMABLE") end)()) == true
    end

    EOC["EOC_HEDGE_WALK_ON_WATER"] = function(ctx)
    if (function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "SWIMMABLE"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "SWIMMABLE") end)() then
        services.messages.add(ctx:expand_text(services.translate("You drop the bark on the water and recite the words of the charm, and as you take your first step, the water feels firm under your feet.")), "good")
        H.eoc_add_effect(H.u(ctx), "effect_hedge_walk_on_water", 1, nil, nil, nil)
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("You must be standing on water or the charm will have no effect.")), "bad")
        return false
    end
    end

    COND["EOC_HEDGE_WALK_ON_WATER_CONTINUANCE_2"] = function(ctx)
        return ((function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "SWIMMABLE"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "SWIMMABLE") end)()) == true
    end

    eoc_hedge_walk_on_water_continuance_2 = function(ctx)
    if (function() local s = H.char_snap(H.u(ctx)); local fg = H.safe_id('json_flag', "SWIMMABLE"); if not s or not s.creature or not fg then return false end; return services.gameplay.environment.terrain_has_flag(s.creature.position, "SWIMMABLE") end)() then
        if H.char_effect_dur(H.u(ctx), "effect_hedge_walk_on_water", "") <= 2 then
            H.eoc_add_effect(H.u(ctx), "effect_hedge_walk_on_water", 2, nil, nil, nil)
        else
            H.eoc_add_effect(H.u(ctx), "effect_hedge_walk_on_water", 1, nil, nil, nil)
        end
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("As you step on solid ground again, the charm fades.")), "neutral")
        do local _eg = H.safe_id('effect', "effect_hedge_walk_on_water"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return false
    end
    end
    EOC["EOC_HEDGE_WALK_ON_WATER_CONTINUANCE_2"] = eoc_hedge_walk_on_water_continuance_2

    COND["EOC_HEDGE_WALK_ON_WATER_RUNNING_CANCEL"] = function(ctx)
        return (H.has_effect(H.u(ctx), "effect_hedge_walk_on_water")) and ("run" == (H.var_str("context", nil, ctx, "movement_mode", "")))
    end

    EOC["EOC_HEDGE_WALK_ON_WATER_RUNNING_CANCEL"] = function(ctx)
    if (H.has_effect(H.u(ctx), "effect_hedge_walk_on_water")) and ("run" == (H.var_str("context", nil, ctx, "movement_mode", ""))) then
        do local _eg = H.safe_id('effect', "effect_hedge_walk_on_water"); local _bp = (nil ~= nil) and H.safe_id('body_part', nil) or nil; if H.u(ctx) and _eg then services.effects.remove(H.u(ctx), _eg, _bp) end end
        return true
    end
    return false
    end

    COND["EOC_HEDGE_WEARING_RAZIEL_PROTECTIVE_AMULET"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_hedge_magic_kamea_of_protection")
    end

    EOC["EOC_HEDGE_WEARING_RAZIEL_PROTECTIVE_AMULET"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_hedge_magic_kamea_of_protection") then
        if services.random.native_probability((1), (100)) then
            H.consume_item(H.u(ctx), "item_hedge_raziel_amulet_protection", 1, 0)
            H.eoc_spawn_item(H.u(ctx), "item_hedge_raziel_amulet_protection_done", 1, false, true, nil)
        end
        return true
    end
    return false
    end

    EOC["EOC_ITEM_HEDGE_WITCHLIGHT_DISMISS_ACTUAL"] = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The witchlight vanishes without a sound.")), "neutral")
    do local g = H.safe_id('item', "item_hedge_witchlight"); if g and H.u(ctx) then services.inventory.remove_type(H.u(ctx), g) end end
    return true
    end

    COND["EOC_LUCID_DREAM_SWITCH"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_lucid_dream")
    end

    EOC["EOC_LUCID_DREAM_SWITCH"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_lucid_dream") then
        H.run_eoc("EOC_LUCID_DREAM_FORCE_END", ctx, nil, nil, nil)
        return true
    else
        H.run_eoc("EOC_LUCID_DREAM_FORCE_START", ctx, nil, nil, nil)
        return false
    end
    end

    COND["EOC_MINIMUM_TIME_ASLEEP"] = function(ctx)
        return (((H.char_snap(H.u(ctx)) or {}).needs or {}).sleepiness or 0) <= 100
    end

    eoc_minimum_time_asleep = function(ctx)
    if (((H.char_snap(H.u(ctx)) or {}).needs or {}).sleepiness or 0) <= 100 then
        H.set_char_val_extra(H.u(ctx), "sleepiness", 100, "=")
        return true
    end
    return false
    end
    EOC["EOC_MINIMUM_TIME_ASLEEP"] = eoc_minimum_time_asleep

    EOC["EOC_SHAPESHIFTING_ARMOR_CHECK_RETURN_ARMOR_TO_NORMAL"] = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { flags = { "SHAPESHIFTED_ARMOR" } } }, { "EOC_SHAPESHIFTING_ARMOR_CHECK_SUBSUME_INTO_FORM_REMOVE_FLAGS" }, {  })
    return true
    end

    EOC["EOC_SHAPESHIFTING_ARMOR_CHECK_SUBSUME_INTO_FORM"] = function(ctx)
    H.eoc_run_inv_eocs(H.u(ctx), ctx, "all", nil, { { worn_only = true } }, { "EOC_SHAPESHIFTING_ARMOR_CHECK_SUBSUME_INTO_FORM_APPLY_FLAGS" }, {  })
    return true
    end

    EOC["EOC_SHAPESHIFTING_ARMOR_CHECK_SUBSUME_INTO_FORM_APPLY_FLAGS"] = function(ctx)
    if (not (H.char_has_flag(H.npc(ctx), "SEMITANGIBLE"))) and (not (H.char_has_flag(H.npc(ctx), "UNRESTRICTED"))) and (not (H.char_has_flag(H.npc(ctx), "INTEGRATED"))) then
        do local _g = H.safe_id('json_flag', "SHAPESHIFTED_ARMOR"); if H.npc(ctx) and _g then services.items.set_flag(H.npc(ctx), _g, true) end end
        do local _g = H.safe_id('json_flag', "SEMITANGIBLE"); if H.npc(ctx) and _g then services.items.set_flag(H.npc(ctx), _g, true) end end
        do local _g = H.safe_id('json_flag', "UNRESTRICTED"); if H.npc(ctx) and _g then services.items.set_flag(H.npc(ctx), _g, true) end end
        do local _g = H.safe_id('json_flag', "INTANGIBLE_ARMOR"); if H.npc(ctx) and _g then services.items.set_flag(H.npc(ctx), _g, true) end end
        do local _g = H.safe_id('json_flag', "UNBREAKABLE"); if H.npc(ctx) and _g then services.items.set_flag(H.npc(ctx), _g, true) end end
    end
    return true
    end

    EOC["EOC_SHAPESHIFTING_ARMOR_CHECK_SUBSUME_INTO_FORM_REMOVE_FLAGS"] = function(ctx)
    do local _g = H.safe_id('json_flag', "SEMITANGIBLE"); if H.npc(ctx) and _g then services.items.set_flag(H.npc(ctx), _g, false) end end
    do local _g = H.safe_id('json_flag', "INTANGIBLE_ARMOR"); if H.npc(ctx) and _g then services.items.set_flag(H.npc(ctx), _g, false) end end
    do local _g = H.safe_id('json_flag', "UNRESTRICTED"); if H.npc(ctx) and _g then services.items.set_flag(H.npc(ctx), _g, false) end end
    do local _g = H.safe_id('json_flag', "SHAPESHIFTED_ARMOR"); if H.npc(ctx) and _g then services.items.set_flag(H.npc(ctx), _g, false) end end
    do local _g = H.safe_id('json_flag', "UNBREAKABLE"); if H.npc(ctx) and _g then services.items.set_flag(H.npc(ctx), _g, false) end end
    return true
    end

    eoc_sleep_shield_sevenoclock_2 = function(ctx)
    H.eoc_add_effect(H.u(ctx), "sleep", 28800, nil, nil, nil)
    H.eoc_add_effect(H.u(ctx), "effect_hedge_no_nightmares", 28800, nil, nil, nil)
    H.eoc_add_effect(H.u(ctx), "effect_sleep_shield", 259200, nil, nil, nil)
    H.eoc_loc_var(H.u(ctx), ctx, "actor", "SLEEP_SHIELD_location", nil, nil, nil, { min_radius = 0, max_radius = 0 }, nil, false, true, {  }, {  })
    H.eoc_loc_var(H.u(ctx), ctx, "actor", "SLEEP_SHIELD_destination", nil, nil, nil, { min_radius = 0, max_radius = 0 }, { dz = 10 }, true, true, {  }, {  })
    H.teleport_to_var(ctx, "actor", H.u(ctx), "SLEEP_SHIELD_destination", { force = true })
    return true
    end
    EOC["EOC_SLEEP_SHIELD_SEVENOCLOCK_2"] = eoc_sleep_shield_sevenoclock_2

    eoc_succesful_roll_remainder_alchemy = function(ctx)
    services.messages.add(ctx:expand_text(services.translate("As you wake up from vivid dreams, you realize your subconscious has revealed to you a new secret of alchemy.")), "neutral")
    return true
    end
    EOC["EOC_SUCCESFUL_ROLL_REMAINDER_ALCHEMY"] = eoc_succesful_roll_remainder_alchemy

    COND["EOC_XE_XE_OPERATIVE_MAGIC_SQUARES_BOOK_UNDERSTANDING"] = function(ctx)
        return H.u(ctx) ~= nil and services.characters.has_profession(H.u(ctx), "xe_hedge_mage_magic_squares").value == true
    end

    EOC["EOC_XE_XE_OPERATIVE_MAGIC_SQUARES_BOOK_UNDERSTANDING"] = function(ctx)
    if H.u(ctx) ~= nil and services.characters.has_profession(H.u(ctx), "xe_hedge_mage_magic_squares").value == true then
        H.set_var("actor", H.u(ctx), ctx, "deciphered_spellbook_hedge_abramelin_the_mage", 1)
        return true
    end
    return false
    end

    COND["eoc_eggsac_mantain_or_remove_switch"] = function(ctx)
        return H.char_has_trait(H.u(ctx), "EGGSAC_SURVIVABLE") == 1
    end

    eoc_eggsac_mantain_or_remove_switch = function(ctx)
    if H.char_has_trait(H.u(ctx), "EGGSAC_SURVIVABLE") == 1 then
        do
            local _ids, _wts = {}, {}
            table.insert(_ids, "eggsac_mantain"); table.insert(_wts, math.max(0, 10))
            table.insert(_ids, "eggsac_remove"); table.insert(_wts, math.max(0, (((H.char_snap(H.u(ctx)) or {}).stats or {}).strength or 0)))
            local _wi = services.random.weighted_index(_wts)
            if _wi and _ids[_wi] then H.run_eoc(_ids[_wi], ctx) end
        end
        return true
    else
        do
            local _ids, _wts = {}, {}
            table.insert(_ids, "eggsac_mantain"); table.insert(_wts, math.max(0, 25))
            table.insert(_ids, "eggsac_remove"); table.insert(_wts, math.max(0, (((H.char_snap(H.u(ctx)) or {}).stats or {}).strength or 0)))
            local _wi = services.random.weighted_index(_wts)
            if _wi and _ids[_wi] then H.run_eoc(_ids[_wi], ctx) end
        end
        return false
    end
    end
    EOC["eoc_eggsac_mantain_or_remove_switch"] = eoc_eggsac_mantain_or_remove_switch

    EOC["hedge_see_fae_necklace"] = function(ctx)
    H.eoc_spawn_item(H.u(ctx), "hedge_see_fae_necklace", 1, true, false, nil)
    return true
    end

    COND["EOC_HEDGE_ASTRAL_PROJECTION_TOO_MUCH_WEARINESS_ENDS"] = function(ctx)
        return (("weary_5" == (H.var_str("context", nil, ctx, "effect", ""))) or ("weary_6" == (H.var_str("context", nil, ctx, "effect", ""))) or ("weary_7" == (H.var_str("context", nil, ctx, "effect", ""))) or ("weary_8" == (H.var_str("context", nil, ctx, "effect", "")))) and (H.char_has_trait(H.u(ctx), "ASTRAL_PROJECTION_APPEARANCE") == 1)
    end

    EOC["EOC_HEDGE_ASTRAL_PROJECTION_TOO_MUCH_WEARINESS_ENDS"] = function(ctx)
    if (("weary_5" == (H.var_str("context", nil, ctx, "effect", ""))) or ("weary_6" == (H.var_str("context", nil, ctx, "effect", ""))) or ("weary_7" == (H.var_str("context", nil, ctx, "effect", ""))) or ("weary_8" == (H.var_str("context", nil, ctx, "effect", "")))) and (H.char_has_trait(H.u(ctx), "ASTRAL_PROJECTION_APPEARANCE") == 1) then
        eoc_hedge_astral_projection_deactivate(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_HEDGE_ASTRAL_PROJECTION_WEARINESS_RECURRING"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_hedge_astral_projection")
    end

    EOC["EOC_HEDGE_ASTRAL_PROJECTION_WEARINESS_RECURRING"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_hedge_astral_projection") then
        eoc_hedge_astral_projection_weariness_application(H.sub_ctx(ctx))
        do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_HEDGE_ASTRAL_PROJECTION_WEARINESS_RECURRING", nil) end end
        return true
    end
    return false
    end

    COND["EOC_HEDGE_CHICKEN_SACRIFICE_MAKE_RAIN"] = function(ctx)
        return H.weather_val("temperature") > ((((31) - 32) * 5 / 9) + 273.15)
    end

    EOC["EOC_HEDGE_CHICKEN_SACRIFICE_MAKE_RAIN"] = function(ctx)
    if H.weather_val("temperature") > ((((31) - 32) * 5 / 9) + 273.15) then
        if H.u(ctx) then services.characters.die(H.u(ctx)) end
        eoc_hedge_chicken_sacrifice_make_rain_caster(H.sub_ctx(ctx, nil, "npc"))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("With a quick cut, you slice the chicken's throat and, as you gut it and fill the corpse with the herbs, honey, and milk, you recite the names of the angels seven times.  Despite the sacrifice, nothing happens.  The temperature must be above freezing to call the rains.")), "bad")
        return false
    end
    end

    COND["EOC_HEDGE_MAGIC_MELEE_CHARACTER_CANCEL"] = function(ctx)
        return H.test_eoc("EOC_HEDGE_MAGIC_MELEE_EOC_CONDITIONS", ctx)
    end

    EOC["EOC_HEDGE_MAGIC_MELEE_CHARACTER_CANCEL"] = function(ctx)
    if H.test_eoc("EOC_HEDGE_MAGIC_MELEE_EOC_CONDITIONS", ctx) then
        eoc_hedge_magic_remove_attack_effects(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_HEDGE_MAGIC_MELEE_MONSTER_CANCEL"] = function(ctx)
        return H.test_eoc("EOC_HEDGE_MAGIC_MELEE_EOC_CONDITIONS", ctx)
    end

    EOC["EOC_HEDGE_MAGIC_MELEE_MONSTER_CANCEL"] = function(ctx)
    if H.test_eoc("EOC_HEDGE_MAGIC_MELEE_EOC_CONDITIONS", ctx) then
        eoc_hedge_magic_remove_attack_effects(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_HEDGE_MAGIC_RANGED_CHARACTER_CANCEL"] = function(ctx)
        return H.test_eoc("EOC_HEDGE_MAGIC_RANGED_EOC_CONDITIONS", ctx)
    end

    EOC["EOC_HEDGE_MAGIC_RANGED_CHARACTER_CANCEL"] = function(ctx)
    if H.test_eoc("EOC_HEDGE_MAGIC_RANGED_EOC_CONDITIONS", ctx) then
        eoc_hedge_magic_remove_attack_effects(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_HEDGE_MAGIC_RANGED_MONSTER_CANCEL"] = function(ctx)
        return H.test_eoc("EOC_HEDGE_MAGIC_RANGED_EOC_CONDITIONS", ctx)
    end

    EOC["EOC_HEDGE_MAGIC_RANGED_MONSTER_CANCEL"] = function(ctx)
    if H.test_eoc("EOC_HEDGE_MAGIC_RANGED_EOC_CONDITIONS", ctx) then
        eoc_hedge_magic_remove_attack_effects(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_HEDGE_MAGIC_MOVEMENT_CANCEL"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "HEDGE_FOREST_BUSH_SHAPE") == 1) or (H.has_effect(H.u(ctx), "effect_hedge_no_nightmares"))
    end

    EOC["EOC_HEDGE_MAGIC_MOVEMENT_CANCEL"] = function(ctx)
    if (H.char_has_trait(H.u(ctx), "HEDGE_FOREST_BUSH_SHAPE") == 1) or (H.has_effect(H.u(ctx), "effect_hedge_no_nightmares")) then
        eoc_hedge_magic_remove_movement_effects(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    EOC["EOC_HEDGE_MAKE_PLANTS_GROW"] = function(ctx)
    eoc_hedge_make_plants_grow_2(H.sub_ctx(ctx))
    return true
    end

    COND["EOC_HEDGE_TURN_INTO_BEAR_SIDE_EFFECTS"] = function(ctx)
        return H.u(ctx) ~= nil and H.safe_id('json_flag', "SKINCHANGED") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "SKINCHANGED")).value == true
    end

    EOC["EOC_HEDGE_TURN_INTO_BEAR_SIDE_EFFECTS"] = function(ctx)
    if H.u(ctx) ~= nil and H.safe_id('json_flag', "SKINCHANGED") ~= nil and services.inventory.has_worn_flag(H.u(ctx), H.safe_id('json_flag', "SKINCHANGED")).value == true then
        H.eoc_add_effect(H.u(ctx), "effect_skinchanged_penalties", (services.random.native_int(0, H.round_half_away(10800)) + 3600), nil, (H.creature_effect_intensity(H.u(ctx), "effect_skinchanged_penalties") + 1), nil)
        do local _t = math.max(1, H.rand_int(900, 2700)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_HEDGE_TURN_INTO_BEAR_SIDE_EFFECTS_CURE_FAST", nil) end end
        do local _t = math.max(1, H.rand_int(21600, 86400)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_HEDGE_TURN_INTO_BEAR_SIDE_EFFECTS", nil) end end
        if (((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0) <= 3 then
            H.eoc_add_effect(H.u(ctx), "effect_skinchanged_animalistic_mind", 604800, nil, nil, nil)
            services.messages.add(ctx:expand_text(services.translate("It would be so easy to walk off into the forest and forget you had ever been human.")), "mixed")
        end
        return true
    end
    return false
    end

    COND["EOC_HEDGE_WALK_ON_WATER_CONTINUANCE"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_hedge_walk_on_water")
    end

    EOC["EOC_HEDGE_WALK_ON_WATER_CONTINUANCE"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_hedge_walk_on_water") then
        eoc_hedge_walk_on_water_continuance_2(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_HEDGE_TURN_INTO_BEAR_UNWEAR_ITEM"] = function(ctx)
        return ("item_hedge_turn_into_bear" == (H.var_str("context", nil, ctx, "itype", "")))
    end

    EOC["EOC_HEDGE_TURN_INTO_BEAR_UNWEAR_ITEM"] = function(ctx)
    if "item_hedge_turn_into_bear" == (H.var_str("context", nil, ctx, "itype", "")) then
        H.lose_trait(H.u(ctx), "TURN_INTO_BEAR_TRAITS")
        do
            local switch_val = H.var_num(H.u(ctx), "preshift_size")
            if switch_val == 1 then
                do local _a = H.u(ctx); if _a then if "/=" == '=' then services.needs.set_calories(_a, math.floor(12 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 12; local _d = ("/=" == '+=') and _nxt or (("/=" == '-=') and -_nxt or (("/=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), ((H.global_var_num("true")) ~= 0)) end end end
            elseif switch_val == 2 then
                do local _a = H.u(ctx); if _a then if "/=" == '=' then services.needs.set_calories(_a, math.floor(6 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 6; local _d = ("/=" == '+=') and _nxt or (("/=" == '-=') and -_nxt or (("/=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), ((H.global_var_num("true")) ~= 0)) end end end
            elseif switch_val == 3 then
                do local _a = H.u(ctx); if _a then if "/=" == '=' then services.needs.set_calories(_a, math.floor(2 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 2; local _d = ("/=" == '+=') and _nxt or (("/=" == '-=') and -_nxt or (("/=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), ((H.global_var_num("true")) ~= 0)) end end end
            elseif switch_val == 4 then
                do local _a = H.u(ctx); if _a then if "/=" == '=' then services.needs.set_calories(_a, math.floor(1.5 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 1.5; local _d = ("/=" == '+=') and _nxt or (("/=" == '-=') and -_nxt or (("/=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), ((H.global_var_num("true")) ~= 0)) end end end
            elseif switch_val == 5 then
            end
        end
        H.run_eoc("EOC_SHAPESHIFTING_ARMOR_CHECK_RETURN_ARMOR_TO_NORMAL", ctx, nil, nil, nil)
        do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_HEDGE_TURN_INTO_BEAR_UNWEAR_ITEM_FOLLOWUP", nil) end end
        return true
    end
    return false
    end

    COND["EOC_SLEEP_SHIELD_SEVENOCLOCK"] = function(ctx)
        return not (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 10)
    end

    eoc_sleep_shield_sevenoclock = function(ctx)
    if not (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == 10) then
        eoc_sleep_shield_sevenoclock_2(H.sub_ctx(ctx))
        return true
    else
        services.messages.add(ctx:expand_text(services.translate("Distrustful of the shenanigans you used to bring him at such a high altitude, the Man of the Nineteenth Hour refuses to shield you!")), "bad")
        return false
    end
    end
    EOC["EOC_SLEEP_SHIELD_SEVENOCLOCK"] = eoc_sleep_shield_sevenoclock

    COND["EOC_ALCHEMY1"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "perk_ALCHEMY1") == 1) and (not (H.has_effect(H.u(ctx), "mental_exhaustion")))
    end

    eoc_alchemy1 = function(ctx)
    if (H.char_has_trait(H.u(ctx), "perk_ALCHEMY1") == 1) and (not (H.has_effect(H.u(ctx), "mental_exhaustion"))) then
        do local _ok = false; local _ids = {}; for _, s in ipairs({ "extra_str_aspirin", "blackout_rage_drink", "sixdust", "small_blessing_brigit" }) do local g = H.safe_id("recipe", s); if g then table.insert(_ids, g) end end; if H.u(ctx) and #_ids > 0 then local r = services.progression.grant_random_missing(H.u(ctx), "recipe", _ids); _ok = (r.ok and r.value and r.value.granted ~= nil) end; 
            if _ok then eoc_succesful_roll_remainder_alchemy(H.sub_ctx(ctx)) end
        end
        H.eoc_add_effect(H.u(ctx), "mental_exhaustion", 86400, nil, 1, nil)
        return true
    end
    return false
    end
    EOC["EOC_ALCHEMY1"] = eoc_alchemy1

    COND["eoc_eggsac_host"] = function(ctx)
        return (H.moon_phase() == 3) and ((H.char_has_trait(H.u(ctx), "EGGSAC_SURVIVABLE") == 1) or (H.char_has_trait(H.u(ctx), "EGGSAC_FATAL") == 1))
    end

    EOC["eoc_eggsac_host"] = function(ctx)
    if (H.moon_phase() == 3) and ((H.char_has_trait(H.u(ctx), "EGGSAC_SURVIVABLE") == 1) or (H.char_has_trait(H.u(ctx), "EGGSAC_FATAL") == 1)) then
        eoc_eggsac_mantain_or_remove_switch(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    EOC["EOC_HEDGE_ASTRAL_PROJECTION"] = function(ctx)
    H.eoc_loc_var(H.u(ctx), ctx, "actor", "hedge_astral_projection_original_location", nil, nil, nil, { min_radius = 0, max_radius = 0 }, nil, false, true, {  }, {  })
    H.eoc_add_effect(H.u(ctx), "effect_hedge_astral_projection", -1, nil, nil, nil)
    H.eoc_add_effect(H.u(ctx), "incorporeal", -1, nil, nil, nil)
    services.messages.add(ctx:expand_text(services.translate("As you meditate, you feel your spirit slipping free from your body.")), "good")
    do local _g = H.safe_id('mutation', "ASTRAL_PROJECTION_APPEARANCE"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
    H.eoc_spawn_item(H.u(ctx), "body_astral_projection", 1, false, false, nil)
    H.eoc_spawn_item(H.u(ctx), "item_hedge_astral_projection_cord", 1, false, true, nil)
    local _a88 = H.u(ctx)
    local _sn89 = "hedge_astral_projection_return"
    local _sg90 = (_sn89 ~= "") and H.safe_id("spell", _sn89) or nil
    if _a88 and _sg90 then services.spells.set_level(_a88, _sg90, 0) end
    do local _t = math.max(1, 1); if services.characters then ccb.tasks.after(_t, "eoc:EOC_HEDGE_ASTRAL_PROJECTION_WEARINESS_RECURRING", nil) end end
    return true
    end

    COND["EOC_HEDGE_TURN_INTO_BEAR_WEAR_ITEM"] = function(ctx)
        return ("item_hedge_turn_into_bear" == (H.var_str("context", nil, ctx, "itype", "")))
    end

    EOC["EOC_HEDGE_TURN_INTO_BEAR_WEAR_ITEM"] = function(ctx)
    if "item_hedge_turn_into_bear" == (H.var_str("context", nil, ctx, "itype", "")) then
        services.messages.add(ctx:expand_text(services.translate("As you put the mantle on, your skin writhes, your limbs twist, and thick fur sprouts from your body as you fall onto all fours.")), "neutral")
        H.set_var("actor", H.u(ctx), ctx, "preshift_size", H.char_val_extra(H.u(ctx), "size"))
        do
            local switch_val = H.var_num(H.u(ctx), "preshift_size")
            if switch_val == 1 then
                do local _a = H.u(ctx); if _a then if "*=" == '=' then services.needs.set_calories(_a, math.floor(12 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 12; local _d = ("*=" == '+=') and _nxt or (("*=" == '-=') and -_nxt or (("*=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), ((H.global_var_num("true")) ~= 0)) end end end
            elseif switch_val == 2 then
                do local _a = H.u(ctx); if _a then if "*=" == '=' then services.needs.set_calories(_a, math.floor(6 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 6; local _d = ("*=" == '+=') and _nxt or (("*=" == '-=') and -_nxt or (("*=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), ((H.global_var_num("true")) ~= 0)) end end end
            elseif switch_val == 3 then
                do local _a = H.u(ctx); if _a then if "*=" == '=' then services.needs.set_calories(_a, math.floor(2 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 2; local _d = ("*=" == '+=') and _nxt or (("*=" == '-=') and -_nxt or (("*=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), ((H.global_var_num("true")) ~= 0)) end end end
            elseif switch_val == 4 then
                do local _a = H.u(ctx); if _a then if "*=" == '=' then services.needs.set_calories(_a, math.floor(1.5 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 1.5; local _d = ("*=" == '+=') and _nxt or (("*=" == '-=') and -_nxt or (("*=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), ((H.global_var_num("true")) ~= 0)) end end end
            elseif switch_val == 5 then
            end
        end
        H.run_eoc("EOC_SHAPESHIFTING_ARMOR_CHECK_SUBSUME_INTO_FORM", ctx, nil, nil, nil)
        do local _g = H.safe_id('mutation', "TURN_INTO_BEAR_TRAITS"); if H.u(ctx) and _g then services.mutations.grant(H.u(ctx), _g) end end
        H.eoc_run_inv_eocs(H.u(ctx), ctx, "random", nil, { { worn_only = true } }, { "EOC_HEDGE_TURN_INTO_BEAR_WEAR_ITEM_INTANGIBLE" }, {  })
        H.eoc_run_inv_eocs(H.u(ctx), ctx, "random", nil, { { worn_only = true } }, { "EOC_HEDGE_TURN_INTO_BEAR_WEAR_ITEM_REMOVABLE" }, {  })
        do local _t = math.max(1, H.rand_int(21600, 86400)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_HEDGE_TURN_INTO_BEAR_SIDE_EFFECTS", nil) end end
        return true
    end
    return false
    end

    COND["EOC_SLEEP_NEAR_SEVENOCLOCK"] = function(ctx)
        return H.has_effect(H.u(ctx), "effect_sleep_shield_check")
    end

    EOC["EOC_SLEEP_NEAR_SEVENOCLOCK"] = function(ctx)
    if H.has_effect(H.u(ctx), "effect_sleep_shield_check") then
        eoc_sleep_shield_sevenoclock(H.sub_ctx(ctx))
        eoc_minimum_time_asleep(H.sub_ctx(ctx))
        return true
    end
    return false
    end

    COND["EOC_ALCHEMY2"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "perk_ALCHEMY2") == 1) and (not (H.has_effect(H.u(ctx), "mental_exhaustion")))
    end

    eoc_alchemy2 = function(ctx)
    if (H.char_has_trait(H.u(ctx), "perk_ALCHEMY2") == 1) and (not (H.has_effect(H.u(ctx), "mental_exhaustion"))) then
        do local _ok = false; local _ids = {}; for _, s in ipairs({ "prophets_lsd", "truckers_stamina_pills", "spiritshow_dust", "charm_of_marzanna", "gold_small_from_lead_with_alchemy", "väinämöinens_kantele_imitation" }) do local g = H.safe_id("recipe", s); if g then table.insert(_ids, g) end end; if H.u(ctx) and #_ids > 0 then local r = services.progression.grant_random_missing(H.u(ctx), "recipe", _ids); _ok = (r.ok and r.value and r.value.granted ~= nil) end; 
            if _ok then eoc_succesful_roll_remainder_alchemy(H.sub_ctx(ctx)) end
        end
        H.eoc_add_effect(H.u(ctx), "mental_exhaustion", 172800, nil, 1, nil)
        return true
    else
        eoc_alchemy1(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_ALCHEMY2"] = eoc_alchemy2

    COND["EOC_ALCHEMY3"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "perk_ALCHEMY3") == 1) and (not (H.has_effect(H.u(ctx), "mental_exhaustion")))
    end

    eoc_alchemy3 = function(ctx)
    if (H.char_has_trait(H.u(ctx), "perk_ALCHEMY3") == 1) and (not (H.has_effect(H.u(ctx), "mental_exhaustion"))) then
        do local _ok = false; local _ids = {}; for _, s in ipairs({ "feline_periapta", "lupine_periapta", "cephalopod_periapta", "plant_periapta", "scorpion_periapta", "butterfly_periapta", "spider_periapta", "cold_iron_ingot" }) do local g = H.safe_id("recipe", s); if g then table.insert(_ids, g) end end; if H.u(ctx) and #_ids > 0 then local r = services.progression.grant_random_missing(H.u(ctx), "recipe", _ids); _ok = (r.ok and r.value and r.value.granted ~= nil) end; 
            if _ok then eoc_succesful_roll_remainder_alchemy(H.sub_ctx(ctx)) end
        end
        H.eoc_add_effect(H.u(ctx), "mental_exhaustion", 345600, nil, 1, nil)
        return true
    else
        eoc_alchemy2(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_ALCHEMY3"] = eoc_alchemy3

    COND["EOC_ALCHEMY3_COLD_IRON"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "perk_ALCHEMY3") == 1) and (H.char_has_trait(H.u(ctx), "perk_ALCHEMY3_COLD_IRON") == 1) and (not (H.has_effect(H.u(ctx), "mental_exhaustion")))
    end

    eoc_alchemy3_cold_iron = function(ctx)
    if (H.char_has_trait(H.u(ctx), "perk_ALCHEMY3") == 1) and (H.char_has_trait(H.u(ctx), "perk_ALCHEMY3_COLD_IRON") == 1) and (not (H.has_effect(H.u(ctx), "mental_exhaustion"))) then
        do local _ok = false; local _ids = {}; for _, s in ipairs({ "cold_iron_knife", "cold_iron_arming_sword", "cold_iron_warhammer", "cold_iron_battleaxe", "blood_of_saints" }) do local g = H.safe_id("recipe", s); if g then table.insert(_ids, g) end end; if H.u(ctx) and #_ids > 0 then local r = services.progression.grant_random_missing(H.u(ctx), "recipe", _ids); _ok = (r.ok and r.value and r.value.granted ~= nil) end; 
            if _ok then eoc_succesful_roll_remainder_alchemy(H.sub_ctx(ctx)) end
        end
        H.eoc_add_effect(H.u(ctx), "mental_exhaustion", 345600, nil, 1, nil)
        return true
    else
        eoc_alchemy3(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_ALCHEMY3_COLD_IRON"] = eoc_alchemy3_cold_iron

    COND["EOC_ALCHEMY4"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "perk_ALCHEMY4") == 1) and (not (H.has_effect(H.u(ctx), "mental_exhaustion")))
    end

    eoc_alchemy4 = function(ctx)
    if (H.char_has_trait(H.u(ctx), "perk_ALCHEMY4") == 1) and (not (H.has_effect(H.u(ctx), "mental_exhaustion"))) then
        do local _ok = false; local _ids = {}; for _, s in ipairs({ "life_extension_potion", "gender_potion", "potion_strength", "potion_dex", "hares_leap_potion", "nether_snare" }) do local g = H.safe_id("recipe", s); if g then table.insert(_ids, g) end end; if H.u(ctx) and #_ids > 0 then local r = services.progression.grant_random_missing(H.u(ctx), "recipe", _ids); _ok = (r.ok and r.value and r.value.granted ~= nil) end; 
            if _ok then eoc_succesful_roll_remainder_alchemy(H.sub_ctx(ctx)) end
        end
        H.eoc_add_effect(H.u(ctx), "mental_exhaustion", 691200, nil, 1, nil)
        return true
    else
        eoc_alchemy3_cold_iron(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_ALCHEMY4"] = eoc_alchemy4

    COND["EOC_ALCHEMY5"] = function(ctx)
        return (H.char_has_trait(H.u(ctx), "perk_ALCHEMY5") == 1) and (not (H.has_effect(H.u(ctx), "mental_exhaustion")))
    end

    eoc_alchemy5 = function(ctx)
    if (H.char_has_trait(H.u(ctx), "perk_ALCHEMY5") == 1) and (not (H.has_effect(H.u(ctx), "mental_exhaustion"))) then
        do local _ok = false; local _ids = {}; for _, s in ipairs({ "plant_imbuement", "earth_imbuement", "water_imbuement", "air_imbuement", "fire_imbuement", "doll_imbuement" }) do local g = H.safe_id("recipe", s); if g then table.insert(_ids, g) end end; if H.u(ctx) and #_ids > 0 then local r = services.progression.grant_random_missing(H.u(ctx), "recipe", _ids); _ok = (r.ok and r.value and r.value.granted ~= nil) end; 
            if _ok then eoc_succesful_roll_remainder_alchemy(H.sub_ctx(ctx)) end
        end
        H.eoc_add_effect(H.u(ctx), "mental_exhaustion", 1382400, nil, 1, nil)
        return true
    else
        eoc_alchemy4(H.sub_ctx(ctx))
        return false
    end
    end
    EOC["EOC_ALCHEMY5"] = eoc_alchemy5

    COND["EOC_XE_ALCHEMY_PERK_WAKE_UP_RUN"] = function(ctx)
        return (not (H.has_effect(H.u(ctx), "mental_exhaustion"))) and H.char_has_any_trait(H.u(ctx), { "perk_ALCHEMY1", "perk_ALCHEMY2", "perk_ALCHEMY3", "perk_ALCHEMY3_COLD_IRON", "perk_ALCHEMY4", "perk_ALCHEMY5" })
    end

    EOC["EOC_XE_ALCHEMY_PERK_WAKE_UP_RUN"] = function(ctx)
    if (not (H.has_effect(H.u(ctx), "mental_exhaustion"))) and H.char_has_any_trait(H.u(ctx), { "perk_ALCHEMY1", "perk_ALCHEMY2", "perk_ALCHEMY3", "perk_ALCHEMY3_COLD_IRON", "perk_ALCHEMY4", "perk_ALCHEMY5" }) then
        if (H.char_has_trait(H.u(ctx), "perk_ALCHEMY5") == 1) and (not (H.has_effect(H.u(ctx), "mental_exhaustion"))) then
            eoc_alchemy5(H.sub_ctx(ctx))
        else
            if (H.char_has_trait(H.u(ctx), "perk_ALCHEMY4") == 1) and (not (H.has_effect(H.u(ctx), "mental_exhaustion"))) then
                eoc_alchemy4(H.sub_ctx(ctx))
            else
                if (H.char_has_trait(H.u(ctx), "perk_ALCHEMY3") == 1) and (H.char_has_trait(H.u(ctx), "perk_ALCHEMY3_COLD_IRON") == 1) and (not (H.has_effect(H.u(ctx), "mental_exhaustion"))) then
                    eoc_alchemy3_cold_iron(H.sub_ctx(ctx))
                else
                    if (H.char_has_trait(H.u(ctx), "perk_ALCHEMY3") == 1) and (not (H.has_effect(H.u(ctx), "mental_exhaustion"))) then
                        eoc_alchemy3(H.sub_ctx(ctx))
                    else
                        if (H.char_has_trait(H.u(ctx), "perk_ALCHEMY2") == 1) and (not (H.has_effect(H.u(ctx), "mental_exhaustion"))) then
                            eoc_alchemy2(H.sub_ctx(ctx))
                        else
                            if not (H.has_effect(H.u(ctx), "mental_exhaustion")) then
                                eoc_alchemy1(H.sub_ctx(ctx))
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

end
