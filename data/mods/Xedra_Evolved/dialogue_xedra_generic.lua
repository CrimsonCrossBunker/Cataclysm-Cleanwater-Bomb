-- Xedra_Evolved dialogue_xedra_generic
local ccb = require("ccb")
local services = ccb.services
local E = require("eoc_runtime")
local H = E.H

ccb.runtime.handler("dlg_cond_perk_menu_perk_menu_main", function(ctx)
    return (H.var_num(H.u(ctx), "num_perks") > 0)
end)

ccb.runtime.handler("dlg_cond_perk_menu_main_perk_menu_alchemy3_cold_iron", function(ctx)
    return ((H.char_has_trait(H.u(ctx), "perk_ALCHEMY3") == 1) and H.char_know_recipe(H.u(ctx), "cold_iron_ingot") and (not (H.char_has_trait(H.u(ctx), "perk_ALCHEMY3_COLD_IRON") == 1)))
end)

ccb.runtime.handler("dlg_cond_rescued_1_rescued_infested", function(ctx)
    return (((H.char_has_trait(H.npc(ctx), "EGGSAC_SURVIVABLE") == 1) or (H.char_has_trait(H.npc(ctx), "EGGSAC_FATAL") == 1)) and (H.char_skill(H.u(ctx), "deduction") >= 2))
end)

ccb.runtime.handler("dlg_cond_friend_follower_cast_spell_friend_follower_cast_spell_fair_3", function(ctx)
    return ((H.char_has_trait(H.npc(ctx), "CHANGELING_SEASONAL_MAGIC_SPRING") == 1) and (H.char_spell_level(H.npc(ctx), "changeling_spring_prevent_bad_conditions_spell") >= 1) and (H.char_mana(H.npc(ctx), "maximum") >= math.max(((500 - (H.char_spell_count(H.npc(ctx), "CHANGELING_SEASONAL_MAGIC_SPRING") * 4)) - (H.char_skill(H.npc(ctx), "gramarye") * 8)), 350)))
end)

ccb.runtime.handler("dlg_cond_friend_follower_cast_spell_friend_follower_cast_spell_fair_2", function(ctx)
    return ((H.char_has_trait(H.npc(ctx), "CHANGELING_SEASONAL_MAGIC_SPRING") == 1) and (((H.char_snap(H.u(ctx)) or {}).creature or {}).outside == true) and (((H.char_snap(H.npc(ctx)) or {}).creature or {}).outside == true) and (H.char_spell_level(H.npc(ctx), "changeling_spring_healing_increase_while_outside_spell") >= 1) and (H.char_mana(H.npc(ctx), "maximum") >= math.max(((800 - (H.char_spell_count(H.npc(ctx), "CHANGELING_SEASONAL_MAGIC_SPRING") * 8)) - (H.char_skill(H.npc(ctx), "gramarye") * 15)), 450)))
end)

ccb.runtime.handler("dlg_cond_friend_follower_cast_spell_friend_follower_cast_spell_fair", function(ctx)
    return ((H.char_has_trait(H.npc(ctx), "CHANGELING_SEASONAL_MAGIC_SUMMER") == 1) and (H.char_spell_level(H.npc(ctx), "changeling_summer_protect_from_hot_weather_spell") >= 1) and (H.char_mana(H.npc(ctx), "maximum") >= math.max(((250 - (H.char_spell_count(H.npc(ctx), "CHANGELING_SEASONAL_MAGIC_SUMMER") * 2)) - (H.char_skill(H.npc(ctx), "gramarye") * 4.5)), 100)))
end)

ccb.runtime.handler("dlg_cond_mug_hypnotic_gaze_used", function(ctx)
    return ((H.char_has_trait(H.u(ctx), "HYPNOTIC_GAZE") == 1) and (H.char_vitamin(H.u(ctx), "human_blood_vitamin") >= (-500)))
end)

ccb.runtime.handler("dlg_cond_mug", function(ctx)
    return ((H.char_spell_level(H.u(ctx), "changeling_autumn_scare_humans_spell") > 0) and (H.char_mana(H.u(ctx), "current") > math.max(((300 - (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 4)) - (H.char_skill(H.u(ctx), "gramarye") * 7)), 150)))
end)

ccb.runtime.handler("dlg_cond_mug_trial_global_what_is_the_season", function(ctx)
    return ((services.random.native_int(1, 100) + (0)) > ((((((15 + ((H.global_var_num("global_what_is_the_season") == 1) and (35) or (0))) + ((H.global_var_num("global_what_is_the_season") == 2) and (15) or (0))) + ((H.global_var_num("global_what_is_the_season") == 4) and (15) or (0))) + (5 * 9)) + (H.jmath_xe_fey_magick_mana_penalty(ctx) * 100)) - ((H.char_skill(H.u(ctx), "gramarye") * 6) + (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 4))))
end)

ccb.runtime.handler("dlg_act_perk_menu_perk_menu_main", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "num_perks", (H.var_num(H.u(ctx), "num_perks")) - 1)
end)

ccb.runtime.handler("dlg_act_perk_menu_5", function(ctx)
    ctx:set_conditional("perk_condition", (0 == 0))
end)

ccb.runtime.handler("dlg_act_defense_mode_preset_game_menu_regular_zombies_allowed_special", function(ctx)
    H.set_var("global", nil, ctx, "regular_zombies_allowed", 0)
    H.set_var("global", nil, ctx, "special_zombies_allowed", 0)
    H.set_var("global", nil, ctx, "spiders_allowed", 0)
    H.set_var("global", nil, ctx, "triffids_allowed", 0)
    H.set_var("global", nil, ctx, "robots_allowed", 0)
    H.set_var("global", nil, ctx, "subspace_allowed", 0)
    H.set_var("global", nil, ctx, "exodii_allowed", 1)
    H.find_and_store_loc(H.u(ctx), ctx, "global", "your_spawnpoint", { terrain = "dm_field_office_8" }, { z = 0 }, nil, nil)
    local _a14 = H.u(ctx)
    local _pos13 = H.get_tripoint_var("global", nil, ctx, "your_spawnpoint")
    if _a14 and _pos13 then services.relocation.teleport_character(_a14, _pos13, nil) end
end)

ccb.runtime.handler("dlg_act_offworld_acquisitions_assets_computer_id_success_offworld", function(ctx)
    local _u37 = H.u(ctx)
    if _u37 then services.characters.adjust(_u37, { moves = -math.floor((services.random.native_float(60, (600 - (H.char_skill(H.u(ctx), "computer") * 5)))) * 100) }) end
end)

ccb.runtime.handler("dlg_act_offworld_acquisitions_assets_computer_id_failure_offworld", function(ctx)
    local _u38 = H.u(ctx)
    if _u38 then services.characters.adjust(_u38, { moves = -math.floor((services.random.native_float(30, (600 - (H.char_skill(H.u(ctx), "computer") * 2)))) * 100) }) end
end)

ccb.runtime.handler("dlg_act_offworld_acquisitions", function(ctx)
    H.transform_radius(H.u(ctx), 3, "ter_local_metal_door_opening")
end)

ccb.runtime.handler("dlg_act_offworld_acquisitions_assets_computer_hack_failure", function(ctx)
    H.transform_radius(H.u(ctx), 2, "ter_local_computer_shutdown")
    H.transform_radius(H.u(ctx), 3, "ter_local_metal_door_closing")
end)

ccb.runtime.handler("dlg_act_offworld_acquisitions_raw_materials_computer_id_success", function(ctx)
    local _u39 = H.u(ctx)
    if _u39 then services.characters.adjust(_u39, { moves = -math.floor((services.random.native_float(60, (600 - (H.char_skill(H.u(ctx), "computer") * 5)))) * 100) }) end
end)

ccb.runtime.handler("dlg_act_offworld_acquisitions_raw_materials_computer_id_failure", function(ctx)
    local _u40 = H.u(ctx)
    if _u40 then services.characters.adjust(_u40, { moves = -math.floor((services.random.native_float(30, (600 - (H.char_skill(H.u(ctx), "computer") * 2)))) * 100) }) end
end)

ccb.runtime.handler("dlg_act_offworld_acquisitions_raw_materials_computer_hack_failure", function(ctx)
    H.transform_radius(H.u(ctx), 2, "ter_local_computer_shutdown")
    local _s41 = H.char_snap(H.u(ctx))
    if _s41 and _s41.creature then services.sound.emit(_s41.creature.position, 50, "alert", ctx:expand_text(services.translate("A loud alarm sounds!")), false) end
end)

ccb.runtime.handler("dlg_act_rescued_infested_rescued_1", function(ctx)
    H.lose_trait(H.npc(ctx), "EGGSAC_SURVIVABLE")
    H.lose_trait(H.npc(ctx), "EGGSAC_FATAL")
end)

ccb.runtime.handler("dlg_act_friend_follower_cast_spell_fair_folk_spring_cleansing_duration", function(ctx)
    H.set_var("context", nil, ctx, "duration_lower_bound", (((908.54 + (H.char_spell_count(H.npc(ctx), "CHANGELING_SEASONAL_MAGIC_SPRING") * 186.25)) + (H.char_skill(H.npc(ctx), "gramarye") * 385.43)) * ((H.global_var_num("global_what_is_the_season") == 3) and (0.3) or (1))))
    H.set_var("context", nil, ctx, "duration_upper_bound", (((2448 + (H.char_spell_count(H.npc(ctx), "CHANGELING_SEASONAL_MAGIC_SPRING") * 418.35)) + (H.char_skill(H.npc(ctx), "gramarye") * 985.15)) * ((H.global_var_num("global_what_is_the_season") == 3) and (0.2) or (1))))
    local _a63 = H.npc(ctx)
    if _a63 then services.spells.set_mana_raw(_a63, math.floor((H.char_mana(_a63, "current")) - (math.max(((500 - (H.char_spell_count(H.npc(ctx), "CHANGELING_SEASONAL_MAGIC_SPRING") * 4)) - (H.char_skill(H.npc(ctx), "gramarye") * 8)), 350)))) end
    H.add_effect(H.u(ctx), "effect_changeling_spring_prevent_bad_conditions", services.random.native_float((ctx:get_number("duration_lower_bound") or 0), (ctx:get_number("duration_upper_bound") or 0)))
end)

ccb.runtime.handler("dlg_act_friend_follower_cast_spell_fair_folk_new_growth_duration_lower", function(ctx)
    H.set_var("context", nil, ctx, "duration_lower_bound", ((846.12 + (H.char_spell_count(H.npc(ctx), "CHANGELING_SEASONAL_MAGIC_SPRING") * 129.52)) + (H.char_skill(H.npc(ctx), "gramarye") * 385.42)))
    H.set_var("context", nil, ctx, "duration_upper_bound", ((1685.24 + (H.char_spell_count(H.npc(ctx), "CHANGELING_SEASONAL_MAGIC_SPRING") * 348.15)) + (H.char_skill(H.npc(ctx), "gramarye") * 898.51)))
    local _a64 = H.npc(ctx)
    if _a64 then services.spells.set_mana_raw(_a64, math.floor((H.char_mana(_a64, "current")) - (math.max(((800 - (H.char_spell_count(H.npc(ctx), "CHANGELING_SEASONAL_MAGIC_SPRING") * 8)) - (H.char_skill(H.npc(ctx), "gramarye") * 15)), 450)))) end
    H.add_effect(H.u(ctx), "effect_changeling_spring_healing_increase_while_outside", services.random.native_float((ctx:get_number("duration_lower_bound") or 0), (ctx:get_number("duration_upper_bound") or 0)))
end)

ccb.runtime.handler("dlg_act_mug_success_mug_scarecrow_mien_used", function(ctx)
    local _a67 = H.u(ctx)
    if _a67 then services.spells.set_mana_raw(_a67, math.floor((H.char_mana(_a67, "current")) - (math.max(((300 - (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 4)) - (H.char_skill(H.u(ctx), "gramarye") * 7)), 150)))) end
end)

ccb.runtime.handler("dlg_act_mug_failure", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The glamour fails to take hold!")), "bad")
    local _a68 = H.u(ctx)
    if _a68 then services.spells.set_mana_raw(_a68, math.floor((H.char_mana(_a68, "current")) - (math.max(((300 - (H.char_spell_count(H.u(ctx), "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 4)) - (H.char_skill(H.u(ctx), "gramarye") * 7)), 150)))) end
end)

ccb.runtime.handler("dlg_act_friend_follower_cast_spell_fair_folk_gift_of_warm_blood", function(ctx)
    H.run_eoc("EOC_CHANGELING_SUMMER_PROTECT_FROM_HOT_WEATHER", ctx, nil, "u", nil)
    local _a1 = H.npc(ctx)
    if _a1 then services.spells.set_mana_raw(_a1, math.floor((H.char_mana(_a1, "current")) - (math.max(((250 - (H.char_spell_count(H.npc(ctx), "CHANGELING_SEASONAL_MAGIC_SUMMER") * 2)) - (H.char_skill(H.npc(ctx), "gramarye") * 4.5)), 100)))) end
end)
