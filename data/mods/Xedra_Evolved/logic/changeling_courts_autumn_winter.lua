local ccb = require("ccb")
local hooks = require("ccb_hooks")
local core = require("logic.shared.core")
local weather_glamour = require("logic.shared.weather_glamour")
local services = ccb.services

local SCARE_EXCLUDED_SPECIES = {
    "ROBOT", "ROBOT_FLYING", "NETHER", "NETHER_BURROWING", "FERAL", "VAMPIRE", "RENFIELD",
    "HORROR", "ABERRATION", "NIGHTMARE", "MIGO", "ZOMBIE", "SLIME", "PLANT", "FUNGUS",
    "CYBORG", "CHANGELING", "ARVORE", "HOMULLUS", "IERDE", "SALAMANDER", "SYLPH", "UNDINE",
}

local FEIGN_DEATH_ACTIVITIES = {
    ACT_LOCKPICK = true, ACT_REPAIR_ITEM = true, ACT_MEND_ITEM = true, ACT_VEHICLE_REPAIR = true,
    ACT_RELOAD = true, ACT_FIRSTAID = true, ACT_MILK = true, ACT_HACKSAW = true, ACT_BOLTCUTTING = true,
    ACT_HAIRCUT = true, ACT_SHAVE = true, ACT_CRACKING = true, ACT_READ = true, ACT_EBOOKSAVE = true,
    ACT_TIDY_UP = true, ACT_MOP = true, ACT_VEHICLE_DECONSTRUCTION = true, ACT_VEHICLE_FOLD = true,
    ACT_VEHICLE_UNFOLD = true, ACT_BIKERACK_UNRACKING = true, ACT_BIKERACK_RACKING = true,
    ACT_MULTIPLE_DIS = true, ACT_MULTIPLE_FISH = true, ACT_MULTIPLE_CRAFT = true,
    ACT_MULTIPLE_CHOP_PLANKS = true, ACT_MULTIPLE_CHOP_TREES = true, ACT_MULTIPLE_MINE = true,
    ACT_MULTIPLE_CONSTRUCTION = true, ACT_MULTIPLE_MOP = true, ACT_MULTIPLE_READ = true,
    ACT_FISH = true, ACT_GENERIC_GAME = true, ACT_GAME = true, ACT_DISASSEMBLE = true,
    ACT_MULTIPLE_FARM = true, ACT_HARVEST = true, ACT_FIELD_DRESS = true, ACT_SKIN = true,
    ACT_QUARTER = true, ACT_DISSECT = true, ACT_LONGSALVAGE = true, ACT_BUILD = true, ACT_PICKAXE = true,
    ACT_HAND_CRANK = true, ACT_PICKUP = true, ACT_AUTODRIVE = true, ACT_FERTILIZE_PLOT = true,
    ACT_MOVE_LOOT = true, ACT_UNLOAD_LOOT = true, ACT_INSERT_ITEM = true, ACT_START_FIRE = true,
    ACT_OPEN_GATE = true, ACT_FILL_LIQUID = true, ACT_SHEARING = true, ACT_HOTWIRE_CAR = true,
    ACT_AIM = true, ACT_ATM = true, ACT_START_ENGINES = true, ACT_OXYTORCH = true, ACT_TOOLMOD_ADD = true,
    ACT_CLEAR_RUBBLE = true, ACT_WASH = true, ACT_PRYING = true, ACT_CHOP_LOGS = true,
    ACT_CHOP_PLANKS = true, ACT_JACKHAMMER = true, ACT_CHURN = true, ACT_PLANT_SEED = true,
    ACT_WEAR = true, ACT_WIELD = true, ACT_BINDER_COPY_RECIPE = true, ACT_DATA_HANDLING = true,
    ACT_FURNITURE_MOVE = true, ACT_TENT_PLACE = true, ACT_TENT_DECONSTRUCT = true, ACT_REEL_CABLE = true,
    ACT_SALINE_INFUSE = true,
}

local MORALE_NEUTRALIZE_IDS = {
    "morale_bile", "morale_food_good", "morale_food_hot", "morale_chat", "morale_chat_uncaring",
    "morale_ate_with_table", "morale_ate_without_table", "morale_music", "morale_honey", "morale_game",
    "morale_marloss", "morale_mutagen", "morale_feeling_good", "morale_support", "morale_photos",
    "morale_craving_nicotine", "morale_craving_caffeine", "morale_craving_alcohol", "morale_craving_opiate",
    "morale_craving_speed", "morale_craving_cocaine", "morale_craving_crack", "morale_craving_mutagen",
    "morale_craving_diazepam", "morale_craving_marloss", "morale_food_bad", "morale_cannibal",
    "morale_demicannibal", "morale_vegetarian", "morale_antiveggy", "morale_meatarian", "morale_antimeat",
    "morale_antifruit", "morale_lactose", "morale_antijunk", "morale_antiwheat", "morale_sweettooth",
    "morale_no_digest", "morale_wet", "morale_dried_off", "morale_cold", "morale_hot", "morale_feeling_bad",
    "morale_bad_protein_bar", "morale_killed_innocent", "morale_killed_friend", "morale_killed_monster",
    "morale_mutilate_corpse", "morale_mutagen_elf", "morale_mutagen_chimera", "morale_mutagen_mutation",
    "morale_moodswing", "morale_book", "morale_comfy", "morale_scream", "morale_perm_masochist",
    "morale_perm_radiophile", "morale_perm_noface", "morale_perm_fpmode_on", "morale_perm_hoarder",
    "morale_perm_fancy", "morale_perm_optimist", "morale_perm_badtemper", "morale_perm_numb",
    "morale_perm_constrained", "morale_perm_nomad", "morale_game_found_kitten", "morale_haircut",
    "morale_shave", "morale_vomited", "morale_play_with_pet", "morale_pyromania_startfire",
    "morale_pyromania_nearfire", "morale_pyromania_nofire", "morale_perm_filthy", "morale_butcher",
    "morale_gravedigger", "morale_funeral", "morale_tree_communion", "morale_accomplishment",
    "morale_failure", "morale_nightmare", "morale_migo_bio_tech", "morale_impossible_shape",
    "morale_afs_drugs", "morale_social", "morale_asocial", "morale_sunrise", "morale_sunset",
    "morale_ate_dross", "morale_drank_blood", "morale_craving_lotus_blossom", "morale_forest_unity",
    "morale_broke_fae_ban", "morale_homullus_self_deception", "morale_ierde_meditation",
    "morale_boring_fruit", "morale_vw_no_fun",
}

local BLEED_BODY_PARTS = { "arm_l", "arm_r", "leg_l", "leg_r", "torso", "head" }

local IRON_SENSITIVE_TRAITS = {
    "UNKNOWING_CHANGELING_NOBLE", "FAIR_FOLK_COMMONER_SELECTOR",
    "UNKNOWING_CHANGELING_COMMONER_BROWNIE", "UNKNOWING_CHANGELING_COMMONER_POOKA",
    "UNKNOWING_CHANGELING_COMMONER_SELKIE", "UNKNOWING_CHANGELING_COMMONER_TROW",
    "ARVORE", "SYLPH", "UNDINE", "IERDE", "SALAMANDER", "HOMULLUS", "IRON_ALLERGY",
}

local UNKNOWING_CHANGELING_TRAITS = {
    "UNKNOWING_CHANGELING_NOBLE", "FAIR_FOLK_COMMONER_SELECTOR",
    "UNKNOWING_CHANGELING_COMMONER_BROWNIE", "UNKNOWING_CHANGELING_COMMONER_POOKA",
    "UNKNOWING_CHANGELING_COMMONER_SELKIE", "UNKNOWING_CHANGELING_COMMONER_TROW",
}

local ELEMENTAL_TRAITS = { "ARVORE", "SYLPH", "UNDINE", "IERDE", "SALAMANDER" }
local HIGH_TIER_ELEMENTAL_TRAITS = { "ARVORE", "SYLPH", "UNDINE" }
local EARTH_FIRE_ELEMENTAL_TRAITS = { "IERDE", "SALAMANDER" }

local STEEL_MATERIALS = {
    steel = true, lc_steel = true, mc_steel = true, hc_steel = true, ch_steel = true,
    qt_steel = true, lc_steel_chain = true, mc_steel_chain = true, hc_steel_chain = true,
    ch_steel_chain = true,
}

local function current_season_id()
    local snap = services.time_snapshot()
    return snap and snap.season_id or nil
end

local function global_season_num()
    return core.global_num("global_what_is_the_season")
end

local function is_character_creature(actor)
    return actor ~= nil and core.char_snap(actor) ~= nil
end

local function is_monster_creature(actor)
    return actor ~= nil and core.char_snap(actor) == nil and core.creature_snap(actor) ~= nil
end

local function creature_outside(creature)
    local snap = core.creature_snap(creature)
    return snap ~= nil and snap.outside == true
end

local function creature_has_any_species(creature, species_list)
    if not creature then
        return false
    end
    for _, sp in ipairs(species_list) do
        if core.has_species(creature, sp) then
            return true
        end
    end
    return false
end

local function can_scare_animal(actor)
    return is_monster_creature(actor) and not creature_has_any_species(actor, SCARE_EXCLUDED_SPECIES)
end

local function neutralize_all_morale(actor)
    for _, morale_id in ipairs(MORALE_NEUTRALIZE_IDS) do
        core.remove_morale(actor, morale_id)
    end
end

local function item_matches_materials(material_set)
    return function(_item, snap)
        local mats = snap and snap.materials and snap.materials.items
        if not mats then
            return false
        end
        for _, m in ipairs(mats) do
            if m and m.value and material_set[m.value] then
                return true
            end
        end
        return false
    end
end

local IRON_SEARCH = {
    { worn_only = true, cond_fn = item_matches_materials({ iron = true }) },
    { wielded_only = true, cond_fn = item_matches_materials({ iron = true }) },
}

local STEEL_SEARCH = {
    { worn_only = true, cond_fn = item_matches_materials(STEEL_MATERIALS) },
    { wielded_only = true, cond_fn = item_matches_materials(STEEL_MATERIALS) },
}

local function clear_metal_effects(actor, prefix)
    for tier = 1, 4 do
        core.remove_effect(actor, prefix .. tier)
    end
end

local function apply_iron_intolerance_tiers(actor)
    local has_allergy = core.has_trait_bool(actor, "IRON_ALLERGY")
    local has_unknowing = core.has_any_trait(actor, UNKNOWING_CHANGELING_TRAITS)
    local has_high_elem = core.has_any_trait(actor, HIGH_TIER_ELEMENTAL_TRAITS)
    local has_earth_fire = core.has_any_trait(actor, EARTH_FIRE_ELEMENTAL_TRAITS)
    if (core.has_trait_bool(actor, "HOMULLUS") and has_allergy) or (has_unknowing and not has_allergy) then
        core.add_effect(actor, "effect_xe_iron_intolerance_wearing_iron_tier_1", -1)
    end
    if (has_allergy and not core.has_any_trait(actor, ELEMENTAL_TRAITS)) or (has_earth_fire and not has_allergy) then
        core.add_effect(actor, "effect_xe_iron_intolerance_wearing_iron_tier_2", -1)
    end
    if (has_unknowing and has_allergy) or (has_high_elem and not has_allergy) or (has_earth_fire and has_allergy) then
        core.add_effect(actor, "effect_xe_iron_intolerance_wearing_iron_tier_3", -1)
    end
    if has_high_elem and has_allergy then
        core.add_effect(actor, "effect_xe_iron_intolerance_wearing_iron_tier_4", -1)
    end
end

local function apply_steel_intolerance_tiers(actor)
    local has_allergy = core.has_trait_bool(actor, "IRON_ALLERGY")
    local has_unknowing = core.has_any_trait(actor, UNKNOWING_CHANGELING_TRAITS)
    local has_high_elem = core.has_any_trait(actor, HIGH_TIER_ELEMENTAL_TRAITS)
    local has_earth_fire = core.has_any_trait(actor, EARTH_FIRE_ELEMENTAL_TRAITS)
    if (core.has_trait_bool(actor, "HOMULLUS") and has_allergy) or (has_unknowing and not has_allergy) then
        core.add_effect(actor, "effect_xe_iron_intolerance_wearing_steel_tier_1", -1)
    end
    if (has_allergy and not core.has_any_trait(actor, ELEMENTAL_TRAITS))
        or (has_earth_fire and not has_allergy)
        or (has_unknowing and has_allergy) then
        core.add_effect(actor, "effect_xe_iron_intolerance_wearing_steel_tier_2", -1)
    end
    if (has_high_elem and not has_allergy) or (has_earth_fire and has_allergy) then
        core.add_effect(actor, "effect_xe_iron_intolerance_wearing_steel_tier_3", -1)
    end
    if has_high_elem and has_allergy then
        core.add_effect(actor, "effect_xe_iron_intolerance_wearing_steel_tier_4", -1)
    end
end

local function run_iron_or_steel_check(actor, search_data, on_true_hook, on_false_hook)
    core.run_inv_items(actor, "all", nil, search_data, function()
        hooks.call(on_true_hook, { actor = actor })
    end, function()
        hooks.call(on_false_hook, { actor = actor })
    end)
end

local function check_iron_and_steel(actor)
    run_iron_or_steel_check(actor, IRON_SEARCH,
        "xedra:changeling_courts.xe_iron_intolerance_wearing_iron_result_true",
        "xedra:changeling_courts.xe_iron_intolerance_wearing_iron_result_false")
    run_iron_or_steel_check(actor, STEEL_SEARCH,
        "xedra:changeling_courts.xe_iron_intolerance_wearing_steel_result_true",
        "xedra:changeling_courts.xe_iron_intolerance_wearing_steel_result_false")
end

hooks.define({
    id = "xedra:changeling_courts.arvore_seed_bearer_switch_effects_winter",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if current_season_id() == "winter" then
            core.schedule(86400, "xedra:changeling_courts.arvore_seed_bearer_switch_effects_winter", { actor = actor })
            return true
        end
        core.add_effect(actor, "effect_arvore_seedbearer_available", -1)
        return false
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_autumn_change_weather_dense_fog",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.global_num("magic_weather_dense_fog") ~= 1 then
            core.msg("A thick fog begins to rise.", "neutral", actor)
            core.set_global("magic_weather_dense_fog", 1)
            core.add_effect(actor, "effect_controlling_weather_fog", 21600)
            core.schedule(core.rand_int(15, 45), "xedra:paraclesians.call_next_weather", { actor = actor })
            local cnt = core.spell_count(actor, "CHANGELING_SEASONAL_MAGIC_AUTUMN")
            local sk = core.skill(actor, "gramarye")
            local spring = global_season_num() == 1
            local lo = (458.12 + (cnt * 79.52) + (sk * 153.71)) * (spring and 0.6 or 1)
            local hi = (915.27 + (cnt * 216.85) + (sk * 398.52)) * (spring and 0.4 or 1)
            core.schedule(core.rand_int(lo, hi), "xedra:changeling_courts.changeling_autumn_change_weather_dense_fog_remove", { actor = actor })
            return true
        end
        weather_glamour.clear_dense_fog_weather(actor, "You release your command over the fog and it begins to disperse.", true)
        return false
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_autumn_change_weather_dense_fog_remove",
    kind = "action",
    params = { actor = "creature?" },
    when = function()
        return core.global_num("magic_weather_dense_fog") == 1
    end,
    run = function(p)
        if core.global_num("magic_weather_dense_fog") ~= 1 then
            return false
        end
        local actor = core.resolve_actor(p)
        if creature_outside(actor) then
            core.msg("The thick fog begins to disperse.", "neutral", actor)
        end
        weather_glamour.clear_dense_fog_weather(actor, nil, false)
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_autumn_freeze_in_place",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local caster = core.resolve_target(p)
        core.add_effect(actor, "effect_changeling_autumn_freeze_in_place_target", -1)
        if caster then
            core.add_effect(caster, "effect_changeling_autumn_freeze_in_place_self", -1)
        end
        core.schedule(1, "xedra:changeling_courts.changeling_no_casting_other_glamours_checker", { actor = caster or actor })
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_autumn_freeze_in_place_cancel",
    kind = "action",
    params = { actor = "creature?", effect = "string?" },
    when = function(p)
        return p ~= nil and p.effect == "effect_changeling_autumn_freeze_in_place_self"
    end,
    run = function(p)
        if not (p and p.effect == "effect_changeling_autumn_freeze_in_place_self") then
            return false
        end
        core.cast_spell(core.resolve_actor(p), "changeling_autumn_freeze_in_place_remover", false, nil)
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_autumn_scare_animals",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return can_scare_animal(core.resolve_actor(p))
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if not can_scare_animal(actor) then
            return false
        end
        if not core.has_effect(actor, "effect_changeling_autumn_scare_animals") then
            local base = 25 + (core.spell_count(actor, "CHANGELING_SEASONAL_MAGIC_AUTUMN") * 2) + (core.skill(actor, "gramarye") * 4)
            local mult = (global_season_num() == 1) and 0.5 or 1
            core.set_char_val_extra(actor, "morale", base * mult, "-=")
            core.add_effect(actor, "effect_changeling_autumn_scare_animals", 300)
        end
        return true
    end,
})

for _, spec in ipairs({
    {
        id = "xedra:changeling_courts.changeling_autumn_time_fells_mighty_warrior",
        lo_base = 25.19, lo_spell = 2.84, lo_skill = 4.25,
        hi_base = 50.69, hi_spell = 6.18, hi_skill = 11.14,
        char_eff = "effect_changeling_autumn_wither_with_time_character",
        mon_eff = "effect_changeling_autumn_wither_with_time_monster",
    },
    {
        id = "xedra:changeling_courts.changeling_autumn_touch_of_frailty",
        lo_base = 5.62, lo_spell = 1.85, lo_skill = 2.53,
        hi_base = 12.35, hi_spell = 3.85, hi_skill = 4.98,
        char_eff = "effect_changeling_autumn_touch_of_frailty_character",
        mon_eff = "effect_changeling_autumn_touch_of_frailty_monster",
    },
}) do
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = core.resolve_actor(p)
            local mult = (global_season_num() == 3) and 3 or 1
            local lo, hi = weather_glamour.set_changeling_glamour_duration(
                actor, actor, "CHANGELING_SEASONAL_MAGIC_AUTUMN",
                spec.lo_base, spec.lo_spell, spec.lo_skill,
                spec.hi_base, spec.hi_spell, spec.hi_skill,
                mult, mult
            )
            local eff = is_character_creature(actor) and spec.char_eff or spec.mon_eff
            core.remove_effect(actor, eff)
            core.add_effect(actor, eff, services.random.native_float(lo, hi))
            return true
        end,
    })
end

hooks.define({
    id = "xedra:changeling_courts.changeling_winter_feign_death",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        core.add_effect(actor, "effect_changeling_winter_feign_death", -1)
        if not core.has_effect(actor, "effect_changeling_winter_feign_death_limiter") then
            core.msg("You collapse to the ground as your chest ceases its movements.", "neutral", actor)
            core.schedule(1, "xedra:changeling_courts.changeling_no_casting_other_glamours_checker", { actor = actor })
        else
            core.msg("You collapse to the ground, but nothing seems fooled!", "bad", actor)
            core.remove_effect(actor, "effect_changeling_using_glamour_removes_checker")
        end
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_winter_feign_death_limiter_on_loss",
    kind = "action",
    params = { actor = "creature?", effect = "string?" },
    when = function(p)
        return p ~= nil and p.effect == "effect_changeling_winter_feign_death"
    end,
    run = function(p)
        if not (p and p.effect == "effect_changeling_winter_feign_death") then
            return false
        end
        local actor = core.resolve_actor(p)
        core.add_effect(actor, "effect_changeling_winter_feign_death_limiter", 60)
        core.remove_effect(actor, "effect_changeling_using_glamour_removes_checker")
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_winter_feign_death_lost_on_activity",
    kind = "action",
    params = { actor = "creature?", activity = "string?" },
    when = function(p)
        local actor = core.resolve_actor(p)
        return core.has_effect(actor, "effect_changeling_winter_feign_death")
            and p ~= nil and FEIGN_DEATH_ACTIVITIES[p.activity or ""] == true
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if not (core.has_effect(actor, "effect_changeling_winter_feign_death")
            and p ~= nil and FEIGN_DEATH_ACTIVITIES[p.activity or ""] == true) then
            return false
        end
        core.remove_effect(actor, "effect_changeling_winter_feign_death")
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_winter_freeze_target_in_place",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local caster = core.resolve_target(p) or actor
        local lo, hi = weather_glamour.set_changeling_glamour_duration(actor, caster, "CHANGELING_SEASONAL_MAGIC_WINTER", 2.51, 2.45, 3.5, 6.52, 5.55, 7.91)
        local can_freeze = is_character_creature(actor)
            or (core.creature_volume(actor) >= (60 + (core.spell_count(caster, "CHANGELING_SEASONAL_MAGIC_WINTER") * 5000)))
        if not can_freeze then
            core.msg("The target easily shatters the ice!", "bad", caster)
            return true
        end
        local season = current_season_id()
        local eff = (season == "winter")
            and "effect_changeling_winter_freeze_target_in_place_during_winter"
            or "effect_changeling_winter_freeze_target_in_place_not_winter"
        local lo_mult = (season == "summer") and 0.6 or 1
        local hi_mult = (season == "summer") and 0.4 or 1
        core.remove_effect(actor, eff)
        core.add_effect(actor, eff, services.random.native_float(lo * lo_mult, hi * hi_mult))
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_winter_hail_attack",
    kind = "action",
    params = {
        actor = "creature?",
        target_pos = "tripoint?",
        changeling_winter_hail_attack_location = "tripoint?",
    },
    run = function(p)
        local actor = core.resolve_actor(p)
        core.msg("Select target.", "neutral", actor)
        local loc = p and (p.target_pos or p.changeling_winter_hail_attack_location) or nil
        if not loc and core.is_avatar(actor) then
            local ok, chosen = pcall(services.targeting.choose_visible_map_square, services.translate("Select target."), 20)
            if ok then
                loc = chosen
            end
        end
        if not loc then
            core.msg("Canceled", "neutral", actor)
            return true
        end
        if core.pos_is_outside(loc) then
            core.cast_spell(actor, "changeling_winter_hail_attack_spell_bash_damage", false, { target = loc })
            core.cast_spell(actor, "changeling_winter_hail_attack_spell_cold_damage", false, { target = loc })
            if current_season_id() ~= "summer" then
                core.cast_spell(actor, "changeling_winter_hail_attack_spell_ice_fields", false, { target = loc })
            end
            core.msg("Ice and hail fall from the sky!", "neutral", actor)
        else
            core.msg("The Tears of the Cailleach must fall outdoors.", "bad", actor)
        end
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.full_morale_neutralization",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        neutralize_all_morale(core.resolve_actor(p))
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_winter_neutralize_morale_continuance",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return core.has_effect(core.resolve_actor(p), "effect_changeling_winter_neutralize_morale")
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_effect(actor, "effect_changeling_winter_neutralize_morale") then
            return false
        end
        neutralize_all_morale(actor)
        core.schedule(60, "xedra:changeling_courts.changeling_winter_neutralize_morale_continuance", { actor = actor })
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_winter_neutralize_morale",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        neutralize_all_morale(actor)
        if current_season_id() ~= "summer" then
            local lo, hi = weather_glamour.set_changeling_glamour_duration(actor, actor, "CHANGELING_SEASONAL_MAGIC_WINTER", 29.12, 15.82, 31.84, 69.52, 41.85, 90.52)
            core.add_effect(actor, "effect_changeling_winter_neutralize_morale", services.random.native_float(lo, hi))
            core.schedule(60, "xedra:changeling_courts.changeling_winter_neutralize_morale_continuance", { actor = actor })
        end
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_winter_pure_area_darkness",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        core.msg("All light dies away.", "neutral", actor)
        local cnt = core.spell_count(actor, "CHANGELING_SEASONAL_MAGIC_WINTER")
        local sk = core.skill(actor, "gramarye")
        local summer = global_season_num() == 2
        local lo = (39.85 + (cnt * 16.78) + (sk * 49.85)) * (summer and 0.3 or 1)
        local hi = (133.47 + (cnt * 68.15) + (sk * 120.85)) * (summer and 0.2 or 1)
        services.weather.override_light(0, services.time.duration_from_turns(core.rand_int(lo, hi)), "")
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.changeling_winter_stop_bleeding",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local bleed_gid = core.safe_id("effect", "bleed")
        for _, bp in ipairs(BLEED_BODY_PARTS) do
            local intensity = core.effect_intensity(actor, "bleed", bp)
            if intensity >= 1 then
                core.damage_creature(actor, "cold", math.max(1, intensity / 10), bp)
                local bp_gid = core.safe_id("body_part", bp)
                if actor and bleed_gid and bp_gid then
                    services.effects.remove(actor, bleed_gid, bp_gid)
                end
            end
        end
        local summer_mult = (global_season_num() == 2) and 0.4 or 1
        local lo, hi = weather_glamour.set_changeling_glamour_duration(
            actor, actor, "CHANGELING_SEASONAL_MAGIC_WINTER",
            18.12, 5.82, 15.46, 35.21, 13.46, 36.46,
            summer_mult, summer_mult
        )
        core.add_effect(actor, "effect_changeling_winter_stop_bleeding", services.random.native_float(lo, hi))
        return true
    end,
})

for _, spec in ipairs({
    {
        id = "xedra:changeling_courts.selkie_change_weather_rainstorm_not_winter",
        limit = 3,
        eff = "effect_controlling_weather_rainstorm",
        init_hook = "xedra:changeling_folk.selkie_change_weather_rainstorm_initiate",
    },
    {
        id = "xedra:changeling_courts.selkie_change_weather_rains_not_winter",
        limit = 2,
        eff = "effect_controlling_weather_rains",
        init_hook = "xedra:changeling_folk.selkie_change_weather_rains_initiate",
    },
}) do
    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = core.resolve_actor(p)
            if core.var_num(actor, "weather_change_limit") <= spec.limit and not core.has_effect(actor, spec.eff) then
                hooks.call(spec.init_hook, { actor = actor })
                return true
            end
            if core.has_effect(actor, spec.eff) then
                core.set_var(actor, "weather_change_limit", 0)
                core.remove_effect(actor, "effect_controlling_weather")
            else
                hooks.call(spec.init_hook, { actor = actor })
            end
            return false
        end,
    })
end

hooks.define({
    id = "xedra:changeling_courts.xe_iron_intolerance_wearing_iron_result_false",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        clear_metal_effects(core.resolve_actor(p), "effect_xe_iron_intolerance_wearing_iron_tier_")
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.xe_iron_intolerance_wearing_iron_result_true",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        apply_iron_intolerance_tiers(core.resolve_actor(p))
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.xe_iron_intolerance_wearing_steel_result_false",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        clear_metal_effects(core.resolve_actor(p), "effect_xe_iron_intolerance_wearing_steel_tier_")
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.xe_iron_intolerance_wearing_steel_result_true",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        apply_steel_intolerance_tiers(core.resolve_actor(p))
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.xe_iron_intolerance_wearing_iron_followup",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        run_iron_or_steel_check(core.resolve_actor(p), IRON_SEARCH,
            "xedra:changeling_courts.xe_iron_intolerance_wearing_iron_result_true",
            "xedra:changeling_courts.xe_iron_intolerance_wearing_iron_result_false")
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.xe_iron_intolerance_wearing_steel_followup",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        run_iron_or_steel_check(core.resolve_actor(p), STEEL_SEARCH,
            "xedra:changeling_courts.xe_iron_intolerance_wearing_steel_result_true",
            "xedra:changeling_courts.xe_iron_intolerance_wearing_steel_result_false")
        return true
    end,
})

hooks.define({
    id = "xedra:changeling_courts.xe_iron_intolerance_unwearing_iron_or_steel",
    kind = "action",
    params = { actor = "creature?" },
    when = function(p)
        return core.has_any_trait(core.resolve_actor(p), IRON_SENSITIVE_TRAITS)
    end,
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_any_trait(actor, IRON_SENSITIVE_TRAITS) then
            return false
        end
        core.schedule(1, "xedra:changeling_courts.xe_iron_intolerance_wearing_iron_followup", { actor = actor })
        core.schedule(1, "xedra:changeling_courts.xe_iron_intolerance_wearing_steel_followup", { actor = actor })
        return true
    end,
})

for _, hook_id in ipairs({
    "xedra:changeling_courts.xe_iron_intolerance_wearing_iron_or_steel",
    "xedra:changeling_courts.xe_iron_intolerance_wielding_iron_or_steel",
}) do
    hooks.define({
        id = hook_id,
        kind = "action",
        params = { actor = "creature?" },
        when = function(p)
            local actor = core.resolve_actor(p)
            return core.has_any_trait(actor, IRON_SENSITIVE_TRAITS)
                and not core.has_effect(actor, "effect_changeling_winter_cut_off_fey_nature")
        end,
        run = function(p)
            local actor = core.resolve_actor(p)
            if not (core.has_any_trait(actor, IRON_SENSITIVE_TRAITS)
                and not core.has_effect(actor, "effect_changeling_winter_cut_off_fey_nature")) then
                return false
            end
            check_iron_and_steel(actor)
            return true
        end,
    })
end
