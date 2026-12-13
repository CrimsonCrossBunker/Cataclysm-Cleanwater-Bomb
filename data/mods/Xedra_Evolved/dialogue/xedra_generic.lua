local ccb = require("ccb")
local hooks = require("ccb_hooks")
local core = require("logic.shared.core")
local formulas = require("logic.shared.formulas")
local services = ccb.services

local function changeling_glamour_threshold_ok(npc, school, spell_id, base, spell_mult, skill_mult, min_cost)
    local cost = math.max((base - (core.spell_count(npc, school) * spell_mult)) - (core.skill(npc, "gramarye") * skill_mult), min_cost)
    return core.has_trait_bool(npc, school)
        and core.spell_level(npc, spell_id) >= 1
        and core.mana(npc, "maximum") >= cost
end

local function spend_autumn_scare_mana(u)
    if u then
        local cost = math.max((300 - (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 4)) - (core.skill(u, "gramarye") * 7), 150)
        services.spells.set_mana_raw(u, math.floor(core.mana(u, "current") - cost))
    end
end

ccb.runtime.handler("dlg_cond_perk_menu_perk_menu_main", function(dctx)
    return core.var_num(dctx:speaker(), "num_perks") > 0
end)

ccb.runtime.handler("dlg_cond_perk_menu_main_perk_menu_alchemy3_cold_iron", function(dctx)
    local u = dctx:speaker()
    return core.has_trait_bool(u, "perk_ALCHEMY3")
        and core.know_recipe(u, "cold_iron_ingot")
        and not core.has_trait_bool(u, "perk_ALCHEMY3_COLD_IRON")
end)

ccb.runtime.handler("dlg_cond_rescued_1_rescued_infested", function(dctx)
    local u = dctx:speaker()
    local npc = dctx:interlocutor()
    return (core.has_trait_bool(npc, "EGGSAC_SURVIVABLE") or core.has_trait_bool(npc, "EGGSAC_FATAL"))
        and core.skill(u, "deduction") >= 2
end)

ccb.runtime.handler("dlg_cond_friend_follower_cast_spell_friend_follower_cast_spell_fair_3", function(dctx)
    return changeling_glamour_threshold_ok(
        dctx:interlocutor(), "CHANGELING_SEASONAL_MAGIC_SPRING",
        "changeling_spring_prevent_bad_conditions_spell", 500, 4, 8, 350
    )
end)

ccb.runtime.handler("dlg_cond_friend_follower_cast_spell_friend_follower_cast_spell_fair_2", function(dctx)
    local u = dctx:speaker()
    local npc = dctx:interlocutor()
    return changeling_glamour_threshold_ok(
        npc, "CHANGELING_SEASONAL_MAGIC_SPRING",
        "changeling_spring_healing_increase_while_outside_spell", 800, 8, 15, 450
    ) and core.is_outside(u) and core.is_outside(npc)
end)

ccb.runtime.handler("dlg_cond_friend_follower_cast_spell_friend_follower_cast_spell_fair", function(dctx)
    return changeling_glamour_threshold_ok(
        dctx:interlocutor(), "CHANGELING_SEASONAL_MAGIC_SUMMER",
        "changeling_summer_protect_from_hot_weather_spell", 250, 2, 4.5, 100
    )
end)

ccb.runtime.handler("dlg_cond_mug_hypnotic_gaze_used", function(dctx)
    local u = dctx:speaker()
    return core.has_trait_bool(u, "HYPNOTIC_GAZE") and core.vitamin(u, "human_blood_vitamin") >= -500
end)

ccb.runtime.handler("dlg_cond_mug", function(dctx)
    local u = dctx:speaker()
    local cost = math.max((300 - (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 4)) - (core.skill(u, "gramarye") * 7), 150)
    return core.spell_level(u, "changeling_autumn_scare_humans_spell") > 0
        and core.mana(u, "current") > cost
end)

ccb.runtime.handler("dlg_cond_mug_trial_global_what_is_the_season", function(dctx)
    local u = dctx:speaker()
    local season = core.global_num("global_what_is_the_season")
    local season_mod = (season == 1 and 35 or 0) + (season == 2 and 15 or 0) + (season == 4 and 15 or 0)
    local difficulty = (15 + season_mod + 45 + (formulas.xe_fey_magick_mana_penalty(u) * 100))
        - ((core.skill(u, "gramarye") * 6) + (core.spell_count(u, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 4))
    return services.random.native_int(1, 100) > difficulty
end)

ccb.runtime.handler("dlg_act_perk_menu_perk_menu_main", function(dctx)
    local u = dctx:speaker()
    core.set_var(u, "num_perks", core.var_num(u, "num_perks") - 1)
end)

ccb.runtime.handler("dlg_act_perk_menu_5", function(dctx)
    dctx:set_conditional("perk_condition", true)
end)

ccb.runtime.handler("dlg_act_defense_mode_preset_game_menu_regular_zombies_allowed_special", function(dctx)
    local u = dctx:speaker()
    for _, key in ipairs({
        "regular_zombies_allowed", "special_zombies_allowed", "spiders_allowed",
        "triffids_allowed", "robots_allowed", "subspace_allowed",
    }) do
        core.set_global(key, 0)
    end
    core.set_global("exodii_allowed", 1)
    local spawnpoint = core.find_location(u, { terrain = "dm_field_office_8" }, { z = 0 })
    if spawnpoint then
        core.set_global("your_spawnpoint", spawnpoint)
        if u then
            services.relocation.teleport_character(u, spawnpoint)
        end
    end
end)

local function apply_computer_id_delay(u, min_sec, comp_mult)
    if u then
        local hi = 600 - (core.skill(u, "computer") * comp_mult)
        services.characters.adjust(u, { moves = -math.floor(services.random.native_float(min_sec, hi) * 100) })
    end
end

ccb.runtime.handler("dlg_act_offworld_acquisitions_assets_computer_id_success_offworld", function(dctx)
    apply_computer_id_delay(dctx:speaker(), 60, 5)
end)
ccb.runtime.handler("dlg_act_offworld_acquisitions_assets_computer_id_failure_offworld", function(dctx)
    apply_computer_id_delay(dctx:speaker(), 30, 2)
end)
ccb.runtime.handler("dlg_act_offworld_acquisitions", function(dctx)
    core.transform_radius(dctx:speaker(), 3, "ter_local_metal_door_opening")
end)
ccb.runtime.handler("dlg_act_offworld_acquisitions_assets_computer_hack_failure", function(dctx)
    local u = dctx:speaker()
    core.transform_radius(u, 2, "ter_local_computer_shutdown")
    core.transform_radius(u, 3, "ter_local_metal_door_closing")
end)
ccb.runtime.handler("dlg_act_offworld_acquisitions_raw_materials_computer_id_success", function(dctx)
    apply_computer_id_delay(dctx:speaker(), 60, 5)
end)
ccb.runtime.handler("dlg_act_offworld_acquisitions_raw_materials_computer_id_failure", function(dctx)
    apply_computer_id_delay(dctx:speaker(), 30, 2)
end)
ccb.runtime.handler("dlg_act_offworld_acquisitions_raw_materials_computer_hack_failure", function(dctx)
    local u = dctx:speaker()
    core.transform_radius(u, 2, "ter_local_computer_shutdown")
    core.emit_sound_at(core.creature_pos(u), 50, "alert", dctx:expand_text(services.translate("A loud alarm sounds!")), false)
end)

ccb.runtime.handler("dlg_act_rescued_infested_rescued_1", function(dctx)
    local npc = dctx:interlocutor()
    core.lose_trait(npc, "EGGSAC_SURVIVABLE")
    core.lose_trait(npc, "EGGSAC_FATAL")
end)

ccb.runtime.handler("dlg_act_friend_follower_cast_spell_fair_folk_spring_cleansing_duration", function(dctx)
    local u = dctx:speaker()
    local npc = dctx:interlocutor()
    local sp_count = core.spell_count(npc, "CHANGELING_SEASONAL_MAGIC_SPRING")
    local gramarye = core.skill(npc, "gramarye")
    local season = core.global_num("global_what_is_the_season")
    local lo = (908.54 + (sp_count * 186.25) + (gramarye * 385.43)) * (season == 3 and 0.3 or 1)
    local hi = (2448 + (sp_count * 418.35) + (gramarye * 985.15)) * (season == 3 and 0.2 or 1)
    dctx:set("duration_lower_bound", lo)
    dctx:set("duration_upper_bound", hi)
    if npc then
        local cost = math.max((500 - (sp_count * 4)) - (gramarye * 8), 350)
        services.spells.set_mana_raw(npc, math.floor(core.mana(npc, "current") - cost))
    end
    core.add_effect(u, "effect_changeling_spring_prevent_bad_conditions", services.random.native_float(lo, hi))
end)

ccb.runtime.handler("dlg_act_friend_follower_cast_spell_fair_folk_new_growth_duration_lower", function(dctx)
    local u = dctx:speaker()
    local npc = dctx:interlocutor()
    local sp_count = core.spell_count(npc, "CHANGELING_SEASONAL_MAGIC_SPRING")
    local gramarye = core.skill(npc, "gramarye")
    local lo = 846.12 + (sp_count * 129.52) + (gramarye * 385.42)
    local hi = 1685.24 + (sp_count * 348.15) + (gramarye * 898.51)
    dctx:set("duration_lower_bound", lo)
    dctx:set("duration_upper_bound", hi)
    if npc then
        local cost = math.max((800 - (sp_count * 8)) - (gramarye * 15), 450)
        services.spells.set_mana_raw(npc, math.floor(core.mana(npc, "current") - cost))
    end
    core.add_effect(u, "effect_changeling_spring_healing_increase_while_outside", services.random.native_float(lo, hi))
end)

ccb.runtime.handler("dlg_act_mug_success_mug_scarecrow_mien_used", function(dctx)
    spend_autumn_scare_mana(dctx:speaker())
end)

ccb.runtime.handler("dlg_act_mug_failure", function(dctx)
    local u = dctx:speaker()
    core.msg("The glamour fails to take hold!", "bad", u)
    spend_autumn_scare_mana(u)
end)

ccb.runtime.handler("dlg_act_friend_follower_cast_spell_fair_folk_gift_of_warm_blood", function(dctx)
    local u = dctx:speaker()
    local npc = dctx:interlocutor()
    hooks.call("xedra:changeling_courts.changeling_summer_protect_from_hot_weather", {
        actor = u,
        target = npc,
    })
    if npc then
        local cost = math.max((250 - (core.spell_count(npc, "CHANGELING_SEASONAL_MAGIC_SUMMER") * 2)) - (core.skill(npc, "gramarye") * 4.5), 100)
        services.spells.set_mana_raw(npc, math.floor(core.mana(npc, "current") - cost))
    end
end)
