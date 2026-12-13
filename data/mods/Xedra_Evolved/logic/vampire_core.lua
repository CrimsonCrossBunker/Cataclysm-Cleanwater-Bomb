local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services

local core = require("logic.shared.core")
local formulas = require("logic.shared.formulas")

local BODY_PARTS = { "arm_l", "arm_r", "leg_l", "leg_r", "torso", "head" }

local BLOODHEAL_LIMBS = {
    { bp = "arm_l", check_bp = "arm_l", label = "left arm" },
    { bp = "arm_r", check_bp = "arm_r", label = "right arm" },
    { bp = "leg_l", check_bp = "leg_l", label = "left leg" },
    { bp = "leg_r", check_bp = "leg_l", label = "right leg" },
}

local NON_DRINK_TRAITS = {
    "ACIDBLOOD", "THRESH_CRUSTACEAN", "THRESH_INSECT",
    "THRESH_CEPHALOPOD", "THRESH_GASTROPOD", "VAMPIRE", "BLOOD_OF_SAINTS",
}

local INVALID_DRINK_SPECIES = {
    "ZOMBIE", "MAMMAL", "AMPHIBIAN", "BIRD", "CYBORG", "REPTILE", "FISH",
    "KRAKEN", "MUTANT", "NETHER", "MIGO", "FUNGUS", "SLIME", "LEECH_PLANT",
    "INSECT", "CENTIPEDE", "INSECT_FLYING", "SPIDER", "PLANT", "MOLLUSK",
    "WORM", "ROBOT", "HORROR", "ABERRATION", "VAMPIRE", "VAMPIRE_ANATHEMA",
}

local FERAL_BUFF_BY_ROLL = {
    [0] = "effect_vampire_monster_strength",
    [2] = "effect_vampire_monster_agility",
    [4] = "effect_vampire_monster_resilience",
    [6] = "effect_vampire_monster_speed",
}

local BLOOD_KCAL_SIZE_CHAIN = {
    { key = "huge", flag = "HUGE", mult = 2, next_hook = "xedra:vampire.blood_to_kcal_convert" },
    { key = "large", flag = "LARGE", mult = 1.5, next_hook = "xedra:vampire.blood_to_kcal_check_size_huge" },
    { key = "small", flag = "SMALL", mult = 1 / 3, next_hook = "xedra:vampire.blood_to_kcal_check_size_large" },
    { key = "tiny", flag = "TINY", mult = 1 / 8, next_hook = "xedra:vampire.blood_to_kcal_check_size_small" },
}

local SHAPESHIFTED_ANIMAL_TRAITS = {
    "VAMPIRE_WOLF_FORM_TRAITS", "WEREWOLF_PRIMAL_FORM_TRAITS",
    "TURN_INTO_BEAR_TRAITS", "TURN_INTO_DEER_TRAITS",
    "TURN_INTO_COUGAR_TRAITS", "TURN_INTO_OWL_TRAITS", "TURN_INTO_RAVEN_TRAITS",
}

local ANIMAL_BANNED_ACTIVITIES = {
    ACT_LOCKPICK = true, ACT_REPAIR_ITEM = true, ACT_MEND_ITEM = true, ACT_VEHICLE_REPAIR = true,
    ACT_RELOAD = true, ACT_FIRSTAID = true, ACT_MILK = true, ACT_HACKSAW = true,
    ACT_BOLTCUTTING = true, ACT_HAIRCUT = true, ACT_SHAVE = true, ACT_CRACKING = true,
    ACT_READ = true, ACT_EBOOKSAVE = true, ACT_TIDY_UP = true, ACT_MOP = true,
    ACT_VEHICLE_DECONSTRUCTION = true, ACT_VEHICLE_FOLD = true, ACT_VEHICLE_UNFOLD = true,
    ACT_BIKERACK_UNRACKING = true, ACT_BIKERACK_RACKING = true, ACT_MULTIPLE_DIS = true,
    ACT_MULTIPLE_FISH = true, ACT_MULTIPLE_CRAFT = true, ACT_MULTIPLE_CHOP_PLANKS = true,
    ACT_MULTIPLE_CHOP_TREES = true, ACT_MULTIPLE_MINE = true, ACT_MULTIPLE_CONSTRUCTION = true,
    ACT_MULTIPLE_MOP = true, ACT_MULTIPLE_READ = true, ACT_FISH = true, ACT_GENERIC_GAME = true,
    ACT_GAME = true, ACT_DISASSEMBLE = true, ACT_MULTIPLE_FARM = true, ACT_HARVEST = true,
    ACT_FIELD_DRESS = true, ACT_SKIN = true, ACT_QUARTER = true, ACT_DISSECT = true,
    ACT_LONGSALVAGE = true, ACT_BUILD = true, ACT_PICKAXE = true, ACT_HAND_CRANK = true,
    ACT_PICKUP = true, ACT_AUTODRIVE = true, ACT_FERTILIZE_PLOT = true, ACT_MOVE_LOOT = true,
    ACT_UNLOAD_LOOT = true, ACT_INSERT_ITEM = true, ACT_START_FIRE = true, ACT_OPEN_GATE = true,
    ACT_FILL_LIQUID = true, ACT_SHEARING = true, ACT_HOTWIRE_CAR = true, ACT_AIM = true,
    ACT_ATM = true, ACT_START_ENGINES = true, ACT_OXYTORCH = true, ACT_TOOLMOD_ADD = true,
    ACT_CLEAR_RUBBLE = true, ACT_WASH = true, ACT_PRYING = true, ACT_CHOP_LOGS = true,
    ACT_CHOP_PLANKS = true, ACT_JACKHAMMER = true, ACT_CHURN = true, ACT_PLANT_SEED = true,
    ACT_WEAR = true, ACT_WIELD = true, ACT_BINDER_COPY_RECIPE = true, ACT_DATA_HANDLING = true,
    ACT_FURNITURE_MOVE = true, ACT_TENT_PLACE = true, ACT_TENT_DECONSTRUCT = true,
    ACT_REEL_CABLE = true, ACT_SALINE_INFUSE = true,
}

local function is_outside(actor)
    local snap = core.char_snap(actor)
    return snap ~= nil and snap.creature ~= nil and snap.creature.outside == true
end

local function is_daytime_outdoors(actor)
    return (not services.gameplay.environment.is_night()) and is_outside(actor)
end

local function grant_feral_random_buff(actor)
    local eff = FERAL_BUFF_BY_ROLL[services.random.native_int(0, 6)]
    if eff then core.add_effect(actor, eff, services.random.native_float(15, 45)) end
end

local function is_valid_living_drink_source(target)
    return target ~= nil and not core.has_flag(target, "BLEED_IMMUNE") and not core.has_any_trait(target, NON_DRINK_TRAITS)
end

local function run_blood_to_kcal_convert(actor)
    local snap = core.char_snap(actor)
    local stored = (snap and snap.needs and snap.needs.stored_kcal) or 0
    if core.vitamin(actor, "human_blood_vitamin") > 500 and stored < core.var_num(actor, "calories_needed") then
        core.adjust_vitamin(actor, "human_blood_vitamin", 100, "-=")
        core.adjust_calories(actor, 500, "+=", core.global_num("true") ~= 0)
        core.msg("Some of your stolen blood is consumed by your body, making it a little less gaunt.", "good", actor)
        return true
    end
    return false
end

hooks.define({
    id = "xedra:vampire.charge_stormwrought_blood", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor, w = core.resolve_actor(p), core.weather_id()
        local storm_ok = w == "portal_storm" or (w == "distant_portal_storm" and services.random.native_probability(1, 12)) or w == "close_portal_storm"
        if storm_ok and core.has_item(actor, "stormwrought_blood_itert") and is_outside(actor) then
            core.set_var(actor, "stormwrought_blood_charge", core.var_num(actor, "stormwrought_blood_charge") + 1)
            hooks.call("xedra:vampire.stormwrought_blood_full_charge", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:vampire.stormwrought_blood_low_charge", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.var_num(actor, "stormwrought_blood_charge") >= 1 then core.msg("The stormwrought blood boils a little, then becomes inert again.", "info", actor); return true end
        return false
    end,
})
hooks.define({
    id = "xedra:vampire.stormwrought_blood_high_charge", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.var_num(actor, "stormwrought_blood_charge") >= 10 then core.msg("The stormwrought blood boils intensely for a moment before returning to its inert state.", "info", actor); return true end
        hooks.call("xedra:vampire.stormwrought_blood_low_charge", { actor = actor })
        return false
    end,
})
hooks.define({
    id = "xedra:vampire.stormwrought_blood_full_charge", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.var_num(actor, "stormwrought_blood_charge") >= 25 then
            core.msg("As the stormwrought blood becomes fully charged, it starts simmering.", "good", actor)
            core.remove_item(actor, "stormwrought_blood_itert")
            core.spawn_item(actor, "stormwrought_blood_charged", 1)
            core.set_var(actor, "stormwrought_blood_charge", 0)
            return true
        end
        hooks.call("xedra:vampire.stormwrought_blood_high_charge", { actor = actor })
        return false
    end,
})

hooks.define({
    id = "xedra:vampire.anathema_weakness_need_vampire_blood", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_trait_bool(actor, "ANATHEMA_WEAKNESS_NEED_VAMPIRE_BLOOD") then return core.deact_char(actor, "eoc_deact:EOC_ANATHEMA_WEAKNESS_NEED_VAMPIRE_BLOOD") end
        if not core.has_effect(actor, "effect_recent_vampire_drink") then
            core.add_effect(actor, "effect_anathema_need_vampire_blood", -1, nil, core.effect_intensity(actor, "effect_anathema_need_vampire_blood") + 1)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:vampire.anathema_weakness_need_vampire_blood_drain", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_effect(actor, "effect_anathema_need_vampire_blood") then return core.deact_char(actor, "eoc_deact:EOC_ANATHEMA_WEAKNESS_NEED_VAMPIRE_BLOOD_DRAIN") end
        if core.has_trait_bool(actor, "ANATHEMA_WEAKNESS_NEED_VAMPIRE_BLOOD") and not core.has_effect(actor, "effect_recent_vampire_drink") then
            local nxt = core.var_num(actor, "counter_anathema_need_vampire_blood") + core.effect_intensity(actor, "effect_anathema_need_vampire_blood")
            core.set_var(actor, "counter_anathema_need_vampire_blood", nxt)
            if services.random.native_probability(nxt, 100) then
                core.adjust_vitamin(actor, "human_blood_vitamin", 1 + services.random.native_int(0, 1), "-=")
                core.set_var(actor, "counter_anathema_need_vampire_blood", 0)
            end
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:vampire.arion_drink_blood", kind = "action", params = { actor = "creature?", target = "creature?", damage = "number?" },
    run = function(p)
        if ((type(p) == "table" and tonumber(p.damage)) or 0) <= 0 then return false end
        local drained, target = services.random.native_float(250, 650), p.target
        if target and core.has_any_trait(target, { "VAMPIRE", "DHAMPIR" }) then
            core.adjust_vitamin(target, "blood", drained, "-=")
            core.adjust_vitamin(target, "redcells", drained, "-=")
            core.adjust_vitamin(target, "human_blood_vitamin", drained, "-=")
        end
        return true
    end,
})

hooks.define({
    id = "xedra:vampire.bloodheal_activated", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local is_dhampir = core.has_trait_bool(actor, "DHAMPIR_TRAIT")
        local limb_heal = math.min(
            5 + (formulas.vampire_total_tier_one_traits(actor) * 0.75) + formulas.vampire_total_tier_two_traits(actor)
                + (formulas.vampire_total_tier_three_traits(actor) * 1.25) + (formulas.vampire_total_tier_four_traits_plus_potence(actor) * 2.5)
                + (formulas.vampire_total_tier_five_traits(actor) * 3.5),
            25
        )
        for _, limb in ipairs(BLOODHEAL_LIMBS) do
            if is_dhampir and core.has_effect(actor, "disabled", limb.check_bp) then
                core.msg("But your " .. limb.label .. " is too damaged.  Only time can heal it.", "bad", actor)
            else
                core.set_char_hp(actor, limb.bp, limb_heal, "+=")
            end
        end
        local vital_heal = math.min(
            5 + (formulas.vampire_total_tier_one_traits_plus_potency(actor) * 0.75) + formulas.vampire_total_tier_two_traits(actor)
                + (formulas.vampire_total_tier_three_traits(actor) * 1.25) + (formulas.vampire_total_tier_four_traits_plus_potence(actor) * 2.5)
                + (formulas.vampire_total_tier_five_traits_plus_cauldron(actor) * 3.5),
            25
        )
        core.set_char_hp(actor, "torso", vital_heal, "+=")
        core.set_char_hp(actor, "head", vital_heal, "+=")
        core.msg("You don't have enough blood to heal your wounds.", "bad", actor)
        return true
    end,
})

hooks.define({
    id = "xedra:vampire.blood_addiction_snippet_type", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local awake = not core.has_effect(actor, "sleep")
        services.messages.add(services.snippets.native_random(awake and "blood_addiction" or "blood_addiction_dream") or "", "warning")
        core.add_morale(actor, "morale_craving_blood", -5, -30, 3600, 1800)
        return awake
    end,
})

hooks.define({
    id = "xedra:vampire.blood_addiction", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local threshold = formulas.addiction_rational(2000, 20, core.addiction(actor, "blood", "intensity"))
        if services.random.native_int(0, 2000) <= threshold then
            hooks.call("xedra:vampire.blood_addiction_snippet_type", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:vampire.blood_craving_cause", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_trait_bool(actor, "VAMPIRE_WEAKNESS_BLOOD_CRAVING") and not core.has_effect(actor, "effect_drank_blood_recently") then
            core.add_effect(actor, "blood_craving", 400 + services.random.native_int(0, 600), nil, 1)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:vampire.blood_craving_start", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_trait_bool(actor, "VAMPIRE_WEAKNESS_BLOOD_CRAVING") then return core.deact_char(actor, "eoc_deact:EOC_BLOOD_CRAVING_START") end
        if not core.has_effect(actor, "effect_drank_blood_recently") then
            core.schedule(core.rand_int(180, 360), "xedra:vampire.blood_craving_cause", { actor = actor })
            core.msg("You feel a growing craving for blood.  If you do not drink blood soon, the craving will grow unbearable for a short time.", "bad", actor)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:vampire.break_vampire_truce_2", kind = "action", params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local attacker = type(p) == "table" and p.target or nil
        if attacker and core.has_trait_bool(attacker, "VAMPIRE") and not core.has_effect(attacker, "vampire_attacked_vampire_or_renfield") then
            core.add_effect(attacker, "vampire_attacked_vampire_or_renfield", 10800 + services.random.native_int(0, 43200)); return true
        end
        return false
    end,
})
hooks.define({
    id = "xedra:vampire.break_vampire_truce", kind = "action", params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local victim, attacker = core.resolve_actor(p), type(p) == "table" and p.target or nil
        if attacker and (core.has_species(victim, "VAMPIRE") or core.has_species(victim, "RENFIELD")) then hooks.call("xedra:vampire.break_vampire_truce_2", { actor = victim, target = attacker }); return true end
        return false
    end,
})
hooks.define({
    id = "xedra:vampire.commune_night_map", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.creature_z(actor) >= 0 and services.gameplay.environment.is_night() and is_outside(actor) then
            core.cast_spell(actor, "vampire_map_real", false); core.msg("The children of the night tell you what features of the map are nearby.", "neutral", actor)
        else core.msg("Without the ability to howl into the wilds of the night, there is no response.", "neutral", actor) end
        return true
    end,
})
hooks.define({
    id = "xedra:vampire.avoid_burning_in_sunlight", kind = "action", params = { actor = "creature?" },
    run = function(p) local actor = core.resolve_actor(p); return (not core.has_effect(actor, "vampire_blind_the_sun")) and (not core.has_trait_bool(actor, "mut_skyisland_sunblock_real")) end,
})
hooks.define({
    id = "xedra:vampire.feral_vampire_drink_gain_random_buff", kind = "action", params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor, target = core.resolve_actor(p), type(p) == "table" and p.target or nil
        if not target then return false end
        local is_hf = (core.has_species(target, "HUMAN") or core.has_species(target, "FERAL")) and not core.has_species(target, "VAMPIRE")
        if is_hf or is_valid_living_drink_source(target) then grant_feral_random_buff(actor); return true end
        return false
    end,
})
hooks.define({
    id = "xedra:vampire.feral_vampire_gain_random_buff", kind = "action", params = { actor = "creature?" },
    run = function(p) grant_feral_random_buff(core.resolve_actor(p)); return true end,
})

hooks.define({
    id = "xedra:vampire.hypnotic_gaze_activated_2", kind = "action", params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_trait_bool(actor, "VAMPIRE") and not core.has_effect(actor, "blind") and not core.has_flag(actor, "BLIND") then
            local dur = core.var_num(actor, "vampire_hypnotic_gaze_power_level")
            core.add_effect(actor, "effect_vampire_hypnotism", dur)
            core.add_effect(actor, "dazed", dur)
        else
            core.msg("Your target is unaffected by your gaze!", "bad", actor)
        end
        return true
    end,
})

hooks.define({
    id = "xedra:vampire.hypnotic_gaze_activated", kind = "action", params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor, target = core.resolve_actor(p), type(p) == "table" and p.target or nil
        local lvl = 2 + (core.var_num(target, "vampire_total_tier_one_traits_plus_potency") * 0.5)
            + (core.var_num(target, "vampire_total_tier_two_traits") * 0.75) + (core.var_num(target, "vampire_total_tier_three_traits") * 1.2)
            + (core.var_num(target, "vampire_total_tier_four_traits") * 2.5) + (core.var_num(target, "vampire_total_tier_five_traits_plus_cauldron") * 3.5)
        core.set_var(actor, "vampire_hypnotic_gaze_power_level", lvl)
        hooks.call("xedra:vampire.hypnotic_gaze_activated_2", { actor = actor, target = target })
        return true
    end,
})

hooks.define({
    id = "xedra:vampire.need_living_blood_give_effect", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_trait_bool(actor, "VAMPIRE_WEAKNESS_NEED_LIVING_BLOOD") then return core.deact_char(actor, "eoc_deact:EOC_NEED_LIVING_BLOOD_GIVE_EFFECT") end
        core.add_effect(actor, "vampire_need_living_blood", -1, nil, core.effect_intensity(actor, "vampire_need_living_blood") + 1)
        return true
    end,
})

hooks.define({
    id = "xedra:vampire.set_vampire_trait_numbers_for_npc_use", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_any_trait(actor, { "VAMPIRE", "VAMPIRE2", "VAMPIRE3" }) then
            core.set_var(actor, "vampire_total_tier_one_traits", formulas.vampire_total_tier_one_traits_plus_potency(actor))
            core.set_var(actor, "vampire_total_tier_two_traits", formulas.vampire_total_tier_two_traits(actor))
            core.set_var(actor, "vampire_total_tier_three_traits", formulas.vampire_total_tier_three_traits(actor))
            core.set_var(actor, "vampire_total_tier_four_traits", formulas.vampire_total_tier_four_traits_plus_potence(actor))
            core.set_var(actor, "vampire_total_tier_five_traits", formulas.vampire_total_tier_five_traits_plus_cauldron(actor))
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:vampire.bleed_stolen_blood", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_trait_bool(actor, "VAMPIRE") or core.has_trait_bool(actor, "BLOODTHORNE_DRUID_SYMBIOTIC_PLANT") then return false end
        local bleeding = false
        for _, bp in ipairs(BODY_PARTS) do
            if core.effect_intensity(actor, "bleed", bp) >= 1 then bleeding = true; break end
        end
        if not bleeding then return false end
        core.adjust_vitamin(actor, "blood", 1000, "+=")
        core.adjust_vitamin(actor, "redcells", 1000, "+=")
        for _, bp in ipairs(BODY_PARTS) do
            local inten = core.effect_intensity(actor, "bleed", bp)
            if inten >= 1 then
                core.msg("Bleed intensity for bodypart is <context_val:bleed_intensity>.", "debug", actor, nil, { bleed_intensity = inten })
                core.adjust_vitamin(actor, "human_blood_vitamin", inten * 5, "-=")
            end
        end
        core.msg("You are losing your stolen blood through your bleeding wounds!", "bad", actor)
        core.schedule(10, "xedra:vampire.bleed_stolen_blood", { actor = actor })
        return true
    end,
})

hooks.define({
    id = "xedra:vampire.bleed_check", kind = "action", params = { actor = "creature?", effect = "string?" },
    run = function(p)
        if type(p) == "table" and p.effect == "bleed" then
            local actor = core.resolve_actor(p)
            hooks.call("xedra:vampire.bleed_stolen_blood", { actor = actor })
            hooks.call("xedra:vampire.dhampir_bleed_stolen_blood", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:vampire.drink_blood", kind = "action", params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor, target = core.resolve_actor(p), type(p) == "table" and p.target or nil
        if is_valid_living_drink_source(target) then
            core.add_effect(actor, "star_vampire_blood_drank", 30)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:vampire.earth_slumber_activated_3", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local start = core.find_location(actor, nil, nil, nil, { min_radius = 0, max_radius = 0 })
        local dest = core.find_location(actor, nil, nil, nil, { min_radius = 0, max_radius = 0 }, { dz = -9 }, true)
        if start then core.set_var(actor, "VAMPIRE_sleep_in_earth_starting_point", start) end
        if dest then core.set_var(actor, "VAMPIRE_sleep_in_earth_destination", dest) end
        core.msg("The earth parts beneath you and you sink down into the soil.", "good", actor)
        if dest then core.teleport_actor(actor, dest, { force = true }) end
        return true
    end,
})

hooks.define({
    id = "xedra:vampire.earth_slumber_activated_2", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.creature_z(actor) ~= -9 then
            hooks.call("xedra:vampire.earth_slumber_activated_3", { actor = actor })
            return true
        end
        local start = core.var_tripoint(actor, "VAMPIRE_sleep_in_earth_starting_point")
        if start then core.teleport_actor(actor, start) end
        core.msg("You feel yourself rising until you stand in the clear air once again.", "good", actor)
        return false
    end,
})

hooks.define({
    id = "xedra:vampire.earth_slumber_activated", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        local tid = core.char_terrain_id(actor)
        if core.char_terrain_has_flag(actor, "DIGGABLE") or tid == "t_soil" or tid == "t_rock" or tid == "t_dirt_underground" then
            hooks.call("xedra:vampire.earth_slumber_activated_2", { actor = actor })
            return true
        end
        core.msg("You must be on diggable soil to sink into it.", "bad", actor)
        return false
    end,
})

hooks.define({
    id = "xedra:vampire.fear_gaze_activated_3", kind = "action", params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor, target = core.resolve_actor(p), type(p) == "table" and p.target or nil
        local lvl = core.var_num(actor, "vampire_fear_gaze_power_level")
        if core.is_npc(actor) then
            if target then core.npc_mood_write(target, "fear", lvl / 2, "+=") end
            core.msg("You bare your fangs and hiss at your target.", "neutral", actor)
            core.add_effect(actor, "effect_vampire_fear_gazed", 300)
            return true
        end
        core.set_char_val_extra(actor, "morale", lvl * 5, "-=")
        core.msg("You bare your fangs and hiss at your target.", "neutral", actor)
        core.add_effect(actor, "effect_vampire_fear_gazed", 300)
        return false
    end,
})

hooks.define({
    id = "xedra:vampire.fear_gaze_activated_2", kind = "action", params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_effect(actor, "effect_vampire_fear_gazed") and not core.has_trait_bool(actor, "VAMPIRE") then
            hooks.call("xedra:vampire.fear_gaze_activated_3", { actor = actor, target = type(p) == "table" and p.target or nil })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:vampire.fear_gaze_activated", kind = "action", params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor, target = core.resolve_actor(p), type(p) == "table" and p.target or nil
        local lvl = (core.var_num(target, "vampire_total_tier_one_traits_plus_potency") * 0.5)
            + (core.var_num(target, "vampire_total_tier_two_traits") * 0.75) + core.var_num(target, "vampire_total_tier_three_traits")
            + (core.var_num(target, "vampire_total_tier_four_traits") * 2) + (core.var_num(target, "vampire_total_tier_five_traits_plus_cauldron") * 3)
        core.set_var(actor, "vampire_fear_gaze_power_level", lvl)
        hooks.call("xedra:vampire.fear_gaze_activated_2", { actor = actor, target = target })
        return true
    end,
})

hooks.define({
    id = "xedra:vampire.heal_in_dark", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_trait_bool(actor, "VAMPIRE_HEAL_IN_DARK") then return core.deact_char(actor, "eoc_deact:EOC_VAMPIRE_HEAL_IN_DARK") end
        if is_daytime_outdoors(actor) then return false end
        if core.char_pain(actor) >= 1 then services.characters.adjust(actor, { pain = -3 }) end
        for _, bp in ipairs(BODY_PARTS) do
            if core.char_hp(actor, bp, false) < core.char_hp(actor, bp, true) then core.set_char_hp(actor, bp, 1, "+=") end
            if core.effect_intensity(actor, "bleed", bp) >= 1 then core.add_effect(actor, "bleed", 0, bp, -1) end
        end
        return true
    end,
})

hooks.define({
    id = "xedra:vampire.hunters_perma_hostile", kind = "action", params = {},
    run = function()
        for _, field in ipairs({ "likes", "respects", "trusts" }) do core.adjust_faction_rep("vampire_hunters", field, -100, "=") end
        return true
    end,
})

hooks.define({
    id = "xedra:vampire.invisible_in_dark", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if is_daytime_outdoors(actor) and not core.has_effect(actor, "vampire_blind_the_sun") then
            core.msg("You cannot use this power under the sun's rays.", "bad", actor)
            return false
        end
        core.assign_activity(actor, "ACT_GENERIC_EOC", 1)
        core.adjust_vitamin(actor, "human_blood_vitamin", 300, "-=")
        local base = 200 + (formulas.vampire_total_tier_one_traits_plus_potency(actor) * 20)
            + (formulas.vampire_total_tier_two_traits(actor) * 45) + (formulas.vampire_total_tier_three_traits(actor) * 70)
            + (formulas.vampire_total_tier_four_traits_plus_potence(actor) * 100) + (formulas.vampire_total_tier_five_traits_plus_cauldron(actor) * 150)
        core.add_effect(actor, "effect_vampire_invisible_in_dark", services.random.native_float(0.75, 1.25) * base)
        return true
    end,
})

hooks.define({
    id = "xedra:vampire.mist_form_seep_through_door_window", kind = "action",
    params = { actor = "creature?", target = "tripoint?", vampire_mist_door_or_window_seep = "tripoint?", place_to_teleport = "tripoint?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        core.msg("Select door or window.", "neutral", actor)
        if type(p) == "table" and p.vampire_mist_door_or_window_seep ~= nil then
            core.msg("Select where to appear.", "neutral", actor)
            local dest = p.place_to_teleport or p.target
            if dest then core.teleport_actor(actor, dest) end
        else
            core.msg("You must be near a door or window to seep through.", "neutral", actor)
        end
        return true
    end,
})

hooks.define({
    id = "xedra:vampire.mist_form_trait_activated", kind = "action", params = { actor = "creature?" },
    run = function(p) core.activate_trait(core.resolve_actor(p), "VAMPIRE_MIST_FORM"); return true end,
})

hooks.define({
    id = "xedra:vampire.scent_blood_activated", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if (core.chars_nearby(actor, 30, "any") + core.species_nearby(actor, { "FERAL", "RENFIELD" }, 30)) >= 1 then
            core.msg("The scent of fresh blood fills your nostrils.  There is a human nearby.", "good", actor)
            return true
        end
        core.msg("You do not smell any nearby human blood.", "neutral", actor)
        return false
    end,
})

hooks.define({
    id = "xedra:vampire.torpor_activated", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if is_outside(actor) then
            core.msg("Entering torpor outdoors would only result in you dying from the sun's rays.", "bad", actor)
            return false
        end
        if services.interaction.confirm(core.expand_text(services.translate("Enter torpor?"), actor)) == true then
            core.set_char_val_extra(actor, "sleepiness", 0, "=")
            core.set_char_val_extra(actor, "sleep_deprivation", 0, "=")
            core.msg("You enter torpor.", "info", actor)
            core.assign_activity(actor, "ACT_VAMPIRE_TORPOR", 28800)
            core.add_effect(actor, "effect_vampire_torpor", 28800)
        else
            core.msg("You decide to not enter torpor.", "info", actor)
        end
        return true
    end,
})

hooks.define({
    id = "xedra:vampire.unholy_devastation_bonuses", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_effect(actor, "effect_vampiric_strength") and core.has_trait_bool(actor, "VAMPIRIC_STRENGTH_REFINEMENT_SMASHING_TILES") then
            core.add_effect(actor, "effect_vampire_unholy_devastation", 2, nil, core.effect_intensity(actor, "effect_vampire_unholy_devastation") + 1)
            return true
        end
        return false
    end,
})
hooks.define({
    id = "xedra:vampire.unholy_devastation_bonuses_remove", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_effect(actor, "effect_vampire_unholy_devastation") then core.remove_effect(actor, "effect_vampire_unholy_devastation"); return true end
        return false
    end,
})

hooks.define({
    id = "xedra:vampire.zephyr_water_run_followup", kind = "action", params = { actor = "creature?", movement_mode = "string?" },
    run = function(p)
        local actor, mode = core.resolve_actor(p), type(p) == "table" and p.movement_mode or ""
        if core.char_terrain_has_flag(actor, "SWIMMABLE") and (mode == "walk" or mode == "crouch" or mode == "prone") then
            core.msg("You are moving too slowly and fall into the water.", "bad", actor)
            core.remove_effect(actor, "haste_vampire_water_running"); return true
        end
        return false
    end,
})
hooks.define({
    id = "xedra:vampire.zephyr_water_run", kind = "action", params = { actor = "creature?", movement_mode = "string?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not (core.has_effect(actor, "haste_vampire") and not core.has_trait_bool(actor, "VAMPIRE_WEAKNESS_VAST_WATER_BURN")) then return false end
        if core.has_effect(actor, "haste_vampire_water_running") then
            hooks.call("xedra:vampire.zephyr_water_run_followup", { actor = actor, movement_mode = type(p) == "table" and p.movement_mode or nil })
        elseif not core.char_terrain_has_flag(actor, "SWIMMABLE") then core.add_effect(actor, "haste_vampire_water_running", -1) end
        return true
    end,
})
hooks.define({
    id = "xedra:vampire.vampiric_resilience_flesh_of_marble", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_effect(actor, "effect_vampire_resilience_flesh_of_marble") then core.remove_effect(actor, "effect_vampire_resilience_flesh_of_marble"); return true end
        return false
    end,
})
hooks.define({
    id = "xedra:vampire.xe_shapeshifted_animals_cant_do_that", kind = "action", params = { actor = "creature?", activity = "string?" },
    run = function(p)
        local actor, act = core.resolve_actor(p), type(p) == "table" and p.activity or nil
        if actor and core.has_any_trait(actor, SHAPESHIFTED_ANIMAL_TRAITS) and act and ANIMAL_BANNED_ACTIVITIES[act] then
            services.activities.cancel(actor); core.msg("You can't perform that activity while in the form of an animal.", "bad", actor); return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:vampire.xe_vampire_monster_fear_gaze", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_species(actor, "VAMPIRE") and not core.has_species(actor, "VAMPIRE_ANATHEMA") and not core.has_trait_bool(actor, "VAMPIRE") then
            core.add_effect(actor, "effect_vampire_fear_gazed", 300)
            if not core.has_flag(actor, "MAGIAL_MIND_PROTECTION") then
                core.add_effect(actor, "stunned", core.rand_int(2, 5))
                core.msg("You freeze like a frightened rabbit!", "bad", actor)
            end
            return true
        end
        return false
    end,
})

hooks.define({
    id = "xedra:vampire.last_breath_mist", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not (actor and core.has_trait_bool(actor, "VAMPIRE_LAST_BREATH_MIST") and not core.has_effect(actor, "last_breath_mist_cooldown") and core.vitamin(actor, "human_blood_vitamin") >= 1800) then
            return { prevent_death = false }
        end
        services.characters.prevent_death(actor)
        hooks.call("xedra:vampire.mist_form_trait_activated", { actor = actor })
        for _, bp in ipairs(BODY_PARTS) do core.set_char_hp(actor, bp, math.max(core.char_hp(actor, bp, false), 30), "=") end
        core.clear_fatal_debuffs(actor, true)
        services.characters.adjust(actor, { pain = math.floor(0 - core.char_pain(actor)) })
        core.adjust_vitamin(actor, "redcells", 0, "=")
        core.adjust_vitamin(actor, "blood", 0, "=")
        services.characters.adjust(actor, { pain = math.floor(0 - core.char_pain(actor)) })
        core.set_char_val_extra(actor, "rad", 0, "=")
        local new_pos = core.find_location(actor, nil, nil, nil, { min_radius = 25, max_radius = 30 })
        if new_pos then core.set_global("last_breath_new_pos", new_pos) end
        core.adjust_vitamin(actor, "human_blood_vitamin", 2400, "-=")
        core.add_effect(actor, "last_breath_mist_cooldown", core.has_trait_bool(actor, "VAMPIRE_LAST_BREATH_MIST_UPGRADE") and 302400 or 604800)
        if new_pos then core.teleport_actor(actor, new_pos, { force = true }) end
        core.notice("As you are about to die, your body instinctively turns to mist before reappearing nearby with some of its wounds closed.", actor)
        return { prevent_death = true }
    end,
})

hooks.define({
    id = "xedra:vampire.blood_spiders_itch", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not (core.has_effect(actor, "blood_spiders") or core.has_effect(actor, "stim_overdose")) then
            return core.deact_char(actor, "eoc_deact:blood_spiders_itch")
        end
        if core.has_effect(actor, "blood_spiders") and not core.has_effect(actor, "formication") then
            core.msg("The spiders in your veins itch!", "bad", actor); core.add_effect(actor, "formication", 600, "RANDOM"); return true
        end
        return false
    end,
})
hooks.define({
    id = "xedra:vampire.consume_human_blood", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if core.has_trait_bool(actor, "VAMPIRE") then core.adjust_vitamin(actor, "human_blood_vitamin", 400 + services.random.native_int(0, 100), "+="); return true end
        return false
    end,
})
hooks.define({
    id = "xedra:vampire.blood_to_kcal_convert", kind = "action", params = { actor = "creature?" },
    run = function(p) return run_blood_to_kcal_convert(core.resolve_actor(p)) end,
})
for _, spec in ipairs(BLOOD_KCAL_SIZE_CHAIN) do
    hooks.define({
        id = "xedra:vampire.blood_to_kcal_check_size_" .. spec.key, kind = "action", params = { actor = "creature?" },
        run = function(p)
            local actor = core.resolve_actor(p)
            if core.has_flag(actor, spec.flag) then
                core.set_var(actor, "calories_needed", core.var_num(actor, "calories_needed") * spec.mult)
                run_blood_to_kcal_convert(actor)
                return true
            end
            hooks.call(spec.next_hook, { actor = actor })
            return false
        end,
    })
end
hooks.define({
    id = "xedra:vampire.blood_to_kcal", kind = "action", params = { actor = "creature?" },
    run = function(p)
        local actor = core.resolve_actor(p)
        if not core.has_trait_bool(actor, "BLOOD_DRINKER") then return core.deact_char(actor, "eoc_deact:eoc_vampire_blood_to_kcal") end
        core.set_var(actor, "calories_needed", 95000); hooks.call("xedra:vampire.blood_to_kcal_check_size_tiny", { actor = actor }); return true
    end,
})

hooks.define({
    id = "xedra:vampire.target_valid_drink", kind = "query", params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local target = type(p) == "table" and p.target or nil
        if not is_valid_living_drink_source(target) then return false end
        for _, sp in ipairs(INVALID_DRINK_SPECIES) do
            if core.has_species(target, sp) then return false end
        end
        return true
    end,
})
