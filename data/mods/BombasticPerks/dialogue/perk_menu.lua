--- Dialogue condition and action handlers for perkmenu, welcomemenu, and config_menu.
local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.helpers")
local services = ccb.services

local function dlg_actor(ctx)
    return helpers.resolve_actor(ctx and ctx:speaker() or nil)
end

local function lvl(u)
    return helpers.var_num(u, "current_level")
end

local function str_total(u)
    return helpers.stat_sum(u, "strength_base", "strength_bonus")
end

local function dex_total(u)
    return helpers.stat_sum(u, "dexterity_base", "dexterity_bonus")
end

local function int_total(u)
    return helpers.stat_sum(u, "intelligence_base", "intelligence_bonus")
end

local function per_total(u)
    return helpers.stat_sum(u, "perception_base", "perception_bonus")
end

local function any_craft_skill_ge(u, threshold)
    return helpers.skill_level(u, "chemistry") >= threshold
        or helpers.skill_level(u, "cooking") >= threshold
        or helpers.skill_level(u, "fabrication") >= threshold
        or helpers.skill_level(u, "tailor") >= threshold
        or helpers.skill_level(u, "electronics") >= threshold
end

local function craft_skill_sum(u)
    return helpers.skill_level(u, "chemistry")
        + helpers.skill_level(u, "cooking")
        + helpers.skill_level(u, "fabrication")
        + helpers.skill_level(u, "tailor")
        + helpers.skill_level(u, "electronics")
        + helpers.skill_level(u, "survival")
end

local DIALOGUE_CONDITIONS = {
    dlg_cond_perk_menu_select_perk_menu_main = function(u, ctx)
        return (helpers.var_num(u, "no_prerecs") > 0 or ctx:evaluate_conditional("perk_condition") == true)
            and helpers.var_num(u, "num_perks") > 0
    end,
    dlg_cond_perk_menu_select_playstyle_perk_menu_main = function(u, ctx)
        return (helpers.var_num(u, "no_prerecs") > 0 or ctx:evaluate_conditional("perk_condition") == true)
            and helpers.var_num(u, "playstyle_perks_available") >= 1
            and helpers.var_num(u, "num_perks") > 0
    end,
    dlg_cond_perk_menu_main_perk_menu_playstyle = function(u)
        return helpers.var_num(u, "no_playstyle") == 0
    end,
    dlg_cond_perk_menu_main_magiclysm = function()
        return services.gameplay.mods.is_loaded("magiclysm")
    end,
    dlg_cond_perk_menu_main_mindovermatter = function()
        return services.gameplay.mods.is_loaded("mindovermatter")
    end,
    dlg_cond_perk_menu_playstyle_skyisland = function(u)
        return not (helpers.has_trait(u, "perk_secret_closet_teleporter_paths") or services.gameplay.mods.is_loaded("skyisland"))
    end,
    dlg_cond_perk_menu_metamagic_magiclysm_xedra_evolved = function(u)
        return (not helpers.has_trait(u, "perk_metamagic_silent"))
            and (services.gameplay.mods.is_loaded("magiclysm") or services.gameplay.mods.is_loaded("xedra_evolved"))
    end,
    dlg_cond_perk_menu_metamagic_magiclysm_xedra_evolved_2 = function(u)
        return (not helpers.has_trait(u, "perk_metamagic_still"))
            and (services.gameplay.mods.is_loaded("magiclysm") or services.gameplay.mods.is_loaded("xedra_evolved"))
    end,
    dlg_cond_perk_menu_config_notifications_2 = function(u)
        return helpers.var_num(u, "no_notifications") ~= 0
    end,
    dlg_cond_perk_menu_config_notifications = function(u)
        return helpers.var_num(u, "no_notifications") ~= 1
    end,
    dlg_cond_perk_menu_config_exp_to_level_3 = function(u)
        return helpers.var_num(u, "exp_per_level") ~= 0
    end,
    dlg_cond_perk_menu_config_exp_to_level_4 = function(u)
        return helpers.var_num(u, "exp_per_level") ~= 300
    end,
    dlg_cond_perk_menu_config_exp_to_level_2 = function(u)
        return helpers.var_num(u, "exp_per_level") ~= 1000
    end,
    dlg_cond_perk_menu_config_exp_to_level = function(u)
        return helpers.var_num(u, "exp_per_level") ~= 10000
    end,
    dlg_cond_perk_menu_requirements_perk_menu_config = function(u)
        return helpers.var_num(u, "no_prerecsl") ~= 0
    end,
    dlg_cond_perk_menu_requirements_perk_menu_config_2 = function(u)
        return helpers.var_num(u, "no_prerecsl") ~= 1
    end,
}

for handler_id, pred in pairs(DIALOGUE_CONDITIONS) do
    ccb.runtime.handler(handler_id, function(ctx)
        return pred(dlg_actor(ctx), ctx)
    end)
end

local PERK_PREREQUISITES = {
    dlg_act_perk_menu = function() return true end,
    dlg_act_perk_menu_main_perk_menu_select_15 = function(u)
        return lvl(u) >= 8 and not helpers.has_trait(u, "perk_STR_UP_2")
    end,
    dlg_act_perk_menu_main_perk_menu_select_9 = function(u)
        return helpers.has_trait(u, "perk_STR_UP") and lvl(u) >= 20
    end,
    dlg_act_perk_menu_main_perk_menu_select_46 = function(u)
        return lvl(u) >= 8 and not helpers.has_trait(u, "perk_DEX_UP_2")
    end,
    dlg_act_perk_menu_main_perk_menu_select_4 = function(u)
        return helpers.has_trait(u, "perk_DEX_UP") and lvl(u) >= 20
    end,
    dlg_act_perk_menu_main_perk_menu_select_12 = function(u)
        return lvl(u) >= 8 and not helpers.has_trait(u, "perk_INT_UP_2")
    end,
    dlg_act_perk_menu_main_perk_menu_select_54 = function(u)
        return helpers.has_trait(u, "perk_INT_UP") and lvl(u) >= 20
    end,
    dlg_act_perk_menu_main_perk_menu_select_38 = function(u)
        return lvl(u) >= 8 and not helpers.has_trait(u, "perk_PER_UP_2")
    end,
    dlg_act_perk_menu_main_perk_menu_select_7 = function(u)
        return helpers.has_trait(u, "perk_PER_UP") and lvl(u) >= 20
    end,
    dlg_act_perk_menu_main_perk_menu_select_27 = function(u)
        return per_total(u) >= 13 or helpers.has_trait(u, "SPIRITUAL")
    end,
    dlg_act_perk_menu_main_perk_menu_select_17 = function(u)
        return str_total(u) >= 13 and lvl(u) >= 12
    end,
    dlg_act_perk_menu_main_perk_menu_select_26 = function(u)
        return dex_total(u) >= 13 and lvl(u) >= 12
    end,
    dlg_act_perk_menu_main_perk_menu_select_22 = function(u)
        return per_total(u) >= 13 and lvl(u) >= 12
    end,
    dlg_act_perk_menu_main_perk_menu_select_13 = function(u)
        return str_total(u) >= 12 or helpers.has_trait(u, "perk_STR_UP_2") or helpers.has_trait(u, "perk_way_closedfist")
    end,
    dlg_act_perk_menu_main_perk_menu_select_40 = function(u)
        return not helpers.has_any_trait(u, { "FLIMSY", "FLIMSY2", "FLIMSY3", "GLASSJAW" })
    end,
    dlg_act_perk_menu_main_perk_menu_select_45 = function(u)
        return helpers.has_trait(u, "perk_built_tough") and lvl(u) >= 6
    end,
    dlg_act_perk_menu_main_perk_menu_select_53 = function(u)
        return helpers.skill_level(u, "swimming") >= 4
    end,
    dlg_act_perk_menu_main_perk_menu_select_30 = function(u)
        return helpers.skill_level(u, "swimming") >= 3
    end,
    dlg_act_perk_menu_main_perk_menu_select_49 = function(u)
        return helpers.skill_level(u, "bashing") >= 4 or helpers.skill_level(u, "unarmed") >= 4
    end,
    dlg_act_perk_menu_main_perk_menu_select_16 = function(u)
        return (not helpers.has_trait(u, "GLASSJAW"))
            and (helpers.skill_level(u, "unarmed") >= 4 or helpers.skill_level(u, "melee") >= 4)
    end,
    dlg_act_perk_menu_main_perk_menu_select_20 = function(u)
        return (not helpers.has_any_trait(u, { "perk_way_closedfist", "perk_way_pinchedfingers" }))
            and helpers.skill_level(u, "unarmed") >= 4
            and helpers.skill_level(u, "cutting") >= 4
    end,
    dlg_act_perk_menu_main_perk_menu_select_57 = function(u)
        return (not helpers.has_any_trait(u, { "perk_way_openpalm", "perk_way_pinchedfingers" }))
            and helpers.skill_level(u, "unarmed") >= 4
            and helpers.skill_level(u, "bashing") >= 4
    end,
    dlg_act_perk_menu_main_perk_menu_select_10 = function(u)
        return (not helpers.has_any_trait(u, { "perk_way_closedfist", "perk_way_openpalm" }))
            and helpers.skill_level(u, "unarmed") >= 4
            and helpers.skill_level(u, "stabbing") >= 4
    end,
    dlg_act_perk_menu_main_perk_menu_select_28 = function(u)
        return (not helpers.has_trait(u, "perk_bloody_mess"))
            and (helpers.skill_level(u, "melee") >= 5 or helpers.skill_level(u, "gun") >= 5)
    end,
    dlg_act_perk_menu_main_perk_menu_select_42 = function(u)
        return helpers.skill_level(u, "survival") >= 6
    end,
    dlg_act_perk_menu_main_perk_menu_select_25 = function(u)
        return helpers.skill_level(u, "pistol") >= 3
    end,
    dlg_act_perk_menu_main_perk_menu_select_31 = function(u)
        return not helpers.has_trait(u, "perk_twice_shy")
    end,
    dlg_act_perk_menu_main_perk_menu_select_8 = function(u)
        return not helpers.has_trait(u, "perk_vengeful")
    end,
    dlg_act_perk_menu_main_perk_menu_select_50 = function(u)
        return helpers.has_any_trait(u, { "SOCIAL1", "SOCIAL2" })
            and not helpers.has_any_trait(u, { "PRED1", "PRED2", "PRED3", "PRED4", "SAPIOVORE" })
    end,
    dlg_act_perk_menu_main_perk_menu_select_23 = function(u)
        return not helpers.has_trait(u, "LIGHTEATER")
    end,
    dlg_act_perk_menu_main_perk_menu_select_3 = function(u)
        return helpers.skill_level(u, "swimming") >= 5
    end,
    dlg_act_perk_menu_main_perk_menu_select_35 = function(u)
        return (helpers.has_trait(u, "perk_tuck_and_roll") and helpers.skill_level(u, "swimming") >= 7)
            or helpers.has_proficiency(u, "prof_parkour")
            or (dex_total(u) >= 13 and helpers.skill_level(u, "swimming") >= 5)
    end,
    dlg_act_perk_menu_main_perk_menu_select_48 = function(u)
        return helpers.has_trait(u, "perk_built_tough")
            and not helpers.has_any_trait(u, { "MORE_PAIN", "MORE_PAIN2", "MORE_PAIN3" })
    end,
    dlg_act_perk_menu_main_perk_menu_select_56 = function(u)
        return helpers.skill_level(u, "survival") >= 4
    end,
    dlg_act_perk_menu_main_perk_menu_select_41 = function(u)
        return helpers.has_trait(u, "perk_tingly") and lvl(u) >= 8
    end,
    dlg_act_perk_menu_main_perk_menu_select_59 = function(u)
        return (dex_total(u) >= 12 or helpers.has_trait(u, "perk_DEX_UP_2")) and lvl(u) >= 6
    end,
    dlg_act_perk_menu_main_perk_menu_select_39 = function(u)
        return lvl(u) >= 6 and (dex_total(u) >= 10 or helpers.has_trait(u, "perk_jumpy"))
    end,
    dlg_act_perk_menu_main_perk_menu_select_47 = function(u)
        return craft_skill_sum(u) >= 12
    end,
    dlg_act_perk_menu_main_perk_menu_select_51 = function(u)
        return helpers.has_trait(u, "PACIFIST")
    end,
    dlg_act_perk_menu_main_perk_menu_select_36 = function(u)
        return helpers.skill_level(u, "swimming") >= 6
    end,
    dlg_act_perk_menu_main_perk_menu_select_61 = function(u)
        return not helpers.has_any_trait(u, { "SQUEAMISH", "VEGETARIAN", "HERBIVORE", "VEGAN" })
    end,
    dlg_act_perk_menu_main_perk_menu_select_21 = function(u)
        return helpers.has_trait(u, "perk_blood_drinker") and lvl(u) >= 9
    end,
    dlg_act_perk_menu_main_perk_menu_select_60 = function(u)
        return per_total(u) >= 10 or helpers.has_proficiency(u, "prof_spotting")
    end,
    dlg_act_perk_menu_main_perk_menu_select_33 = function(u)
        return helpers.has_trait(u, "SPIRITUAL")
    end,
    dlg_act_perk_menu_main_perk_menu_select_5 = function(u)
        return helpers.skill_level(u, "firstaid") >= 4
    end,
    dlg_act_perk_menu_main_perk_menu_select_37 = function(u)
        return helpers.skill_level(u, "melee") >= 5
            and dex_total(u) >= 10
            and helpers.proficiency_percent(u, "prof_fencing_weapons_pro") >= 100
    end,
    dlg_act_perk_menu_main_perk_menu_select_44 = function(u)
        return helpers.has_trait(u, "perk_artifact_resonance_detection")
            and not helpers.has_trait(u, "perk_artifact_resonance_exploitation")
    end,
    dlg_act_perk_menu_main_perk_menu_select_29 = function(u)
        return helpers.has_trait(u, "perk_artifact_resonance_detection")
            and not helpers.has_trait(u, "perk_artifact_resonance_reduction")
    end,
    dlg_act_perk_menu_main_perk_menu_select_43 = function(u)
        return any_craft_skill_ge(u, 4)
    end,
    dlg_act_perk_menu_main_perk_menu_select_6 = function(u)
        return not helpers.has_any_trait(u, { "perk_nocturnal", "INSOMNIA" })
    end,
    dlg_act_perk_menu_main_perk_menu_select_62 = function(u)
        return dex_total(u) >= 10
    end,
    dlg_act_perk_menu_main_perk_menu_select_52 = function(u)
        return not helpers.has_trait(u, "perk_noctural")
    end,
    dlg_act_perk_menu_main_perk_menu_select = function(u)
        return dex_total(u) >= 12 or helpers.skill_level(u, "dodge") >= 6
    end,
    dlg_act_perk_menu_main_perk_menu_select_11 = function(u)
        return helpers.skill_level(u, "dodge") >= 8 and helpers.has_trait(u, "perk_lucky_dodge")
    end,
    dlg_act_perk_menu_main_perk_menu_select_55 = function(u)
        return helpers.has_proficiency(u, "prof_welding_basic") or int_total(u) >= 11
    end,
    dlg_act_perk_menu_main_perk_menu_select_18 = function(u)
        return not helpers.has_any_trait(u, { "HATES_BOOKS", "ILLITERATE" })
    end,
    dlg_act_perk_menu_main_perk_menu_select_14 = function(u)
        return helpers.skill_level(u, "melee") >= 4 or helpers.skill_level(u, "unarmed") >= 4
    end,
    dlg_act_perk_menu_main_perk_menu_select_32 = function(u)
        return helpers.has_any_trait(u, { "PRETTY", "BEAUTIFUL", "BEAUTIFUL2", "BEAUTIFUL3" })
    end,
    dlg_act_perk_menu_main_perk_menu_select_19 = function(u)
        return helpers.has_any_trait(u, { "SLEEPY", "perk_sleepy" })
            and not helpers.has_any_trait(u, { "WAKEFUL", "WAKEFUL2", "WAKEFUL3" })
    end,
    dlg_act_perk_menu_main_perk_menu_select_24 = function(u)
        return lvl(u) >= 6
    end,
    dlg_act_perk_menu_main_perk_menu_select_34 = function(u)
        return helpers.skill_level(u, "chemistry") >= 4
    end,
    dlg_act_perk_menu_main_perk_menu_select_2 = function(u)
        return helpers.skill_level(u, "melee") >= 3
    end,
    dlg_act_perk_menu_main_perk_menu_select_58 = function(u)
        return helpers.has_trait(u, "PROF_DICEMASTER")
    end,
    dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_8 = function(u)
        return helpers.skill_level(u, "electronics") >= 4 and helpers.skill_level(u, "firstaid") >= 6
    end,
    dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_13 = function(u)
        return helpers.skill_level(u, "gun") >= 3 and (
            helpers.skill_level(u, "pistol") >= 5
            or helpers.skill_level(u, "rifle") >= 5
            or helpers.skill_level(u, "shotgun") >= 5
            or helpers.skill_level(u, "smg") >= 5
        )
    end,
    dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_3 = function(u)
        return helpers.skill_level(u, "pistol") >= 6
    end,
    dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_24 = function(u)
        return helpers.skill_level(u, "gun") >= 5
    end,
    dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_16 = function(u)
        return helpers.skill_level(u, "archery") >= 8
    end,
    dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_6 = function(u)
        return (not helpers.has_trait(u, "PSYCHOPATH")) and helpers.skill_level(u, "speech") >= 7
    end,
    dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_21 = function(u)
        return str_total(u) >= 12 and helpers.has_trait(u, "perk_STR_UP_2") and helpers.skill_level(u, "cutting") >= 5
    end,
    dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_17 = function(u)
        return not helpers.has_any_trait(u, { "GOURMAND", "perk_big_eater" })
    end,
    dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_18 = function(u)
        return helpers.skill_level(u, "melee") >= 7 or helpers.skill_level(u, "unarmed") >= 7
    end,
    dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_5 = function(u)
        return helpers.skill_level(u, "cooking") >= 5
    end,
    dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_19 = function(u)
        return not helpers.has_any_trait(u, { "perk_early_to_rise", "perk_sleepy" })
    end,
    dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_12 = function(u)
        return lvl(u) >= 12
    end,
    dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_23 = function(u)
        return helpers.skill_level(u, "gun") >= 7 and helpers.skill_level(u, "pistol") >= 7 and lvl(u) >= 12
    end,
    dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_22 = function(u)
        return helpers.has_trait(u, "LIGHTEATER") and not helpers.has_any_trait(u, { "GOURMAND", "perk_big_eater" })
    end,
    dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_14 = function(u)
        return helpers.has_any_trait(u, { "ADDICTIVE", "STIMBOOST" })
    end,
    dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_25 = function(u)
        return not helpers.has_trait(u, "perk_surgical_strikes")
    end,
    dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_4 = function(u)
        return helpers.has_trait(u, "GOODMEMORY")
    end,
    dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_9 = function(u)
        return helpers.skill_level(u, "fabrication") >= 6
    end,
    dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_7 = function(u)
        return helpers.char_need(u, "kcal_percent") >= 200
    end,
    dlg_act_perk_menu_playstyle_perk_menu_select_playstyle = function(u)
        return helpers.skill_level(u, "shotgun") >= 6
    end,
    dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_15 = function(u)
        return helpers.has_trait(u, "perk_secret_closet_storage") and lvl(u) >= 16
    end,
    dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_10 = function(u)
        return helpers.skill_level(u, "cooking") >= 4 and helpers.skill_level(u, "chemistry") >= 5
    end,
    dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_11 = function(u)
        return helpers.skill_level(u, "speech") >= 4
            and helpers.skill_level(u, "survival") >= 8
            and not helpers.has_trait(u, "perk_hive_queen")
    end,
    dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_20 = function(u)
        return helpers.skill_level(u, "speech") >= 9 and not helpers.has_trait(u, "perk_soothing_the_savage_beast")
    end,
    dlg_act_perk_menu_playstyle_perk_menu_select_playstyle_2 = function(u)
        return (helpers.has_trait(u, "perk_DEX_UP_2") or dex_total(u) >= 13) and lvl(u) >= 12
    end,
    dlg_act_perk_menu_playstyle_stormwrought_perk_menu_select_playstyle = function(u)
        return not helpers.has_any_trait(u, {
            "perk_portal_storm_mutator_bird",
            "perk_portal_storm_mutator_feline",
            "perk_portal_storm_mutator_insect",
            "perk_portal_storm_mutator_lupine",
            "perk_portal_storm_mutator_plant",
            "perk_portal_storm_mutator_spider",
        })
    end,
    dlg_act_perk_menu_metamagic_perk_menu_select_4 = function(u)
        return helpers.spell_level(u, "null") >= 12 and lvl(u) >= 9
    end,
    dlg_act_perk_menu_metamagic_perk_menu_select_6 = function(u)
        return helpers.spell_level(u, "null") >= 6
    end,
    dlg_act_perk_menu_metamagic_perk_menu_select = function(u)
        return helpers.spell_level(u, "null") >= 6 and lvl(u) >= 6
    end,
    dlg_act_perk_menu_metamagic_perk_menu_select_7 = function(u)
        return helpers.spell_level(u, "null") >= 4
    end,
    dlg_act_perk_menu_metamagic_perk_menu_select_3 = function(u)
        return helpers.spell_level(u, "null") >= 5
    end,
    dlg_act_perk_menu_metamagic_perk_menu_select_2 = function(u)
        return helpers.spell_level(u, "null") >= 0
    end,
    dlg_act_perk_menu_metamagic_perk_menu_select_5 = function(u)
        return helpers.spell_level(u, "null") >= 14 and lvl(u) >= 12
    end,
}

for handler_id, pred in pairs(PERK_PREREQUISITES) do
    ccb.runtime.handler(handler_id, function(ctx)
        ctx:set_conditional("perk_condition", pred(dlg_actor(ctx)))
    end)
end

local DIALOGUE_ACTIONS = {
    dlg_act_perk_menu_select_trait_id = function(u, ctx)
        helpers.mutate_towards(u, ctx:get_string("trait_id") or "", "ANY", false)
        helpers.set_actor_var(u, "num_perks", helpers.var_num(u, "num_perks") - 1)
    end,
    dlg_act_perk_menu_select_playstyle_trait_id = function(u, ctx)
        helpers.mutate_towards(u, ctx:get_string("trait_id") or "", "ANY", false)
        helpers.set_actor_var(u, "num_perks", helpers.var_num(u, "num_perks") - 1)
        helpers.set_actor_var(u, "playstyle_perks_available", helpers.var_num(u, "playstyle_perks_available") - 1)
    end,
    dlg_act_perk_menu_config_notifications = function(u)
        helpers.set_actor_var(u, "no_notifications", 0)
    end,
    dlg_act_perk_menu_config_notifications_2 = function(u)
        helpers.set_actor_var(u, "no_notifications", 1)
    end,
    dlg_act_perk_menu_config_exp_to_level_2 = function(u)
        helpers.set_actor_var(u, "exp_per_level", 0)
    end,
    dlg_act_perk_menu_4 = function(u)
        helpers.set_actor_var(u, "exp_per_level", 300)
    end,
    dlg_act_perk_menu_config_exp_to_level = function(u)
        helpers.set_actor_var(u, "exp_per_level", 1000)
    end,
    dlg_act_perk_menu_config_exp_to_level_3 = function(u)
        helpers.set_actor_var(u, "exp_per_level", 10000)
    end,
    dlg_act_perk_menu_2 = function(u)
        helpers.set_actor_var(u, "no_prerecs", 0)
    end,
    dlg_act_perk_menu_3 = function(u)
        helpers.set_actor_var(u, "no_prerecs", 1)
    end,
    dlg_act_perk_menu_welcome_first_level_perk_menu_welcome_exp_increment_2 = function(u)
        helpers.set_actor_var(u, "exp_to_perk", 100)
    end,
    dlg_act_perk_menu_welcome_first_level_perk_menu_welcome_exp_increment = function(u)
        helpers.set_actor_var(u, "exp_to_perk", services.interaction.input_number(services.translate("Exp until first level?"), 100).value)
    end,
    dlg_act_perk_menu_welcome_exp_increment_perk_menu_welcome_requirements = function(u)
        helpers.set_actor_var(u, "exp_per_level", services.interaction.input_number(services.translate("Exp increase?"), 300).value)
    end,
    dlg_act_perk_menu_welcome_playstyle_perk_menu_welcome_confirm = function(u)
        helpers.set_actor_var(u, "perks_toward_playstyle_setting", 6)
        helpers.set_actor_var(u, "no_playstyle", 0)
    end,
    dlg_act_perk_menu_welcome_playstyle_perk_menu_welcome_confirm_3 = function(u)
        helpers.set_actor_var(u, "perks_toward_playstyle_setting", services.interaction.input_number(services.translate("Lifestyle perks per playstyle perk?"), 6).value)
        helpers.set_actor_var(u, "no_playstyle", 0)
    end,
    dlg_act_perk_menu_welcome_playstyle_perk_menu_welcome_confirm_2 = function(u)
        helpers.set_actor_var(u, "no_playstyle", 1)
    end,
    dlg_act_perk_menu_welcome_confirm = function(u)
        helpers.set_actor_var(u, "num_perks", 0)
        helpers.set_actor_var(u, "available_exp", 0)
        helpers.set_actor_var(u, "current_level", 0)
        helpers.set_actor_var(u, "playssty", 0)
        helpers.set_actor_var(u, "upgraded_to_new_bombastic_version", 1)
        helpers.set_actor_var(u, "playstyle_perks_available", 0)
    end,
    dlg_act_perk_menu_welcome_give_perk_menu = function(u)
        hooks.call("bombastic_perks:perk_progression.give_perk_menu", { actor = u })
    end,
}

for handler_id, fn in pairs(DIALOGUE_ACTIONS) do
    ccb.runtime.handler(handler_id, function(ctx)
        fn(dlg_actor(ctx), ctx)
    end)
end
