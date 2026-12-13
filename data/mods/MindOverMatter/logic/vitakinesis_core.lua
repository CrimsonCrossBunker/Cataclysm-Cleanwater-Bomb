-- Core Vitakinesis powers: maintained channels, Return from Death, Super Heal, sleep/trance, matrix boost, and Nether checks.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local transition = require("ccb_hooks_transition")
local helpers = require("logic.shared.helpers")
local psionics = require("logic.shared.psionics")
local services = ccb.services

local BODY_PARTS = { "arm_l", "arm_r", "leg_l", "leg_r", "torso", "head" }

local RETURN_DEATH_CLEAR_EFFECTS = {
    "corroding", "onfire", "dazed", "downed", "stunned",
    "venom_blind", "sap", "staggered_character", "nausea",
    "bleed", "blind", "deaf", "effect_vita_return_from_death",
}

local STANDARD_CHANNELED = {
    {
        id = "increased_hp",
        effect = "effect_vita_increase_hp",
        spell = "vita_increased_hp",
        low_mult = 281.65, low_base = 1084.5, high_mult = 681.96, high_base = 2908.42,
        drain_hook = "mom:vitakinesis.vitakin_increased_hp_drain",
        remove_hook = "mom:vitakinesis.vitakin_remove_increased_hp",
        init_hook = "mom:vitakinesis.vitakin_increased_hp_initiate",
        start_msg = "You feel more resilient.",
        add_before_maintenance = true,
    },
    {
        id = "slow_bleeding",
        effect = "effect_vitakin_slow_bleeding",
        spell = "vita_slow_bleeding",
        difficulty = 1,
        low_mult = 18, low_base = 290, high_mult = 163, high_base = 1174,
        drain_hook = "mom:vitakinesis.vitakin_slow_bleeding_drain",
        remove_hook = "mom:vitakinesis.vitakin_remove_slow_bleeding",
        init_hook = "mom:vitakinesis.vitakin_slow_bleeding_initiate",
        start_msg = "You feel a warmth throughout your entire body.",
        add_before_maintenance = true,
        remove_before_maintenance = true,
        remove_effects = {
            "effect_vitakin_slow_bleeding",
            "effect_vitakin_slow_bleeding_01",
            "effect_vitakin_slow_bleeding_02",
            "effect_vitakin_slow_bleeding_03",
        },
    },
}

for i = 1, #STANDARD_CHANNELED do
    local spec = STANDARD_CHANNELED[i]
    hooks.define({
        id = spec.drain_hook,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            return psionics.maintain_channeled_power(helpers.resolve_actor(p), spec)
        end,
    })

    hooks.define({
        id = spec.remove_hook .. ".can",
        kind = "query",
        params = { actor = "creature?" },
        run = function(p)
            return helpers.has_effect(helpers.resolve_actor(p), spec.effect)
        end,
    })

    hooks.define({
        id = spec.remove_hook,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            return psionics.end_channeled_power(helpers.resolve_actor(p), {
                effect = spec.effect,
                remove_before_maintenance = spec.remove_before_maintenance,
                remove_effects = spec.remove_effects,
            })
        end,
    })

    hooks.define({
        id = spec.init_hook,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = helpers.resolve_actor(p)
            if not helpers.has_effect(actor, spec.effect) then
                return psionics.start_channeled_power(actor, {
                    effect = spec.effect,
                    message = spec.start_msg,
                    add_before_maintenance = spec.add_before_maintenance,
                    spell = spec.spell,
                    low_mult = spec.low_mult,
                    low_base = spec.low_base,
                    high_mult = spec.high_mult,
                    high_base = spec.high_base,
                    drain_hook = spec.drain_hook,
                })
            end
            hooks.call(spec.remove_hook, { actor = actor })
            return false
        end,
    })
end

local function define_remove_pair(id, eff, on_remove)
    hooks.define({
        id = id .. ".can",
        kind = "query",
        params = { actor = "creature?" },
        run = function(p)
            return helpers.has_effect(helpers.resolve_actor(p), eff)
        end,
    })

    hooks.define({
        id = id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            return on_remove(helpers.resolve_actor(p))
        end,
    })
end

define_remove_pair("mom:vitakinesis.vitakin_remove_health_power", "effect_vita_health", function(actor)
    return psionics.end_channeled_power(actor, { effect = "effect_vita_health" })
end)

define_remove_pair("mom:vitakinesis.vitakin_remove_cure_disease", "effect_vita_cure_disease", function(actor)
    return psionics.end_channeled_power(actor, { effect = "effect_vita_cure_disease" })
end)

define_remove_pair("mom:vitakinesis.vitakin_remove_no_need_for_sleep", "effect_vitakin_no_need_for_sleep", function(actor)
    return psionics.end_channeled_power(actor, { effect = "effect_vitakin_no_need_for_sleep" })
end)

define_remove_pair("mom:vitakinesis.vitakin_remove_super_heal", "effect_vita_super_heal", function(actor)
    return psionics.end_channeled_power(actor, { effect = "effect_vita_super_heal", maintenance = 2 })
end)

define_remove_pair("mom:vitakinesis.vitakin_remove_concentrated_healing", "effect_vita_concentrated_healing", function(actor)
    return psionics.end_channeled_power(actor, {
        effect = "effect_vita_concentrated_healing",
        remove_before_maintenance = true,
        remove_bodypart = "ALL",
        remove_effects = {
            "effect_vita_concentrated_healing",
            "effect_vita_concentrated_healing_bonus",
            "effect_vita_concentrated_healing_penalty",
        },
    })
end)

define_remove_pair("mom:vitakinesis.vitakin_remove_return_from_death", "effect_vita_return_from_death", function(actor)
    if not helpers.has_effect(actor, "effect_vita_return_from_death") then
        return false
    end
    hooks.call("mom:psionic_maintenance.power_maintenance_minus_one", { actor = actor })
    hooks.schedule(2, "mom:vitakinesis.vitakin_remove_return_from_death_2", { actor = actor }, actor and { scope = "character", actor = actor } or nil)
    return true
end)

hooks.define({
    id = "mom:vitakinesis.vitakin_remove_return_from_death_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "effect_vita_return_from_death") then
            helpers.remove_effect(actor, "effect_vita_return_from_death")
            return true
        end
        return false
    end,
})

local HEALTH_POWER_OPTS = {
    effect = "effect_vita_health",
    spell = "vita_health_power",
    knack_spell = "vita_health_power_knack",
    low_mult = 21, low_base = 354, high_mult = 298, high_base = 1550,
    drain_hook = "mom:vitakinesis.vitakin_health_power_drain",
}

hooks.define({
    id = "mom:vitakinesis.vitakin_health_power_drain",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return psionics.maintain_channeled_power(helpers.resolve_actor(p), HEALTH_POWER_OPTS)
    end,
})

hooks.define({
    id = "mom:vitakinesis.vitakin_health_power_initiate",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "effect_vita_health") then
            helpers.msg("Your skin prickles and you feel like you're bursting with energy.", "good", actor)
            hooks.call("mom:psionic_maintenance.power_maintenance_plus_one", { actor = actor })
            hooks.call("mom:vitakinesis.vitakin_remove_concentrated_healing", { actor = actor })
            helpers.add_effect(actor, "effect_vita_health", -1)
            local lvl = helpers.spell_level(actor, "vita_health_power") + helpers.spell_level(actor, "vita_health_power_knack")
            local mod = psionics.psionic_power_modifiers(actor)
            hooks.schedule(helpers.rand_int(((lvl * 21) + 354) * mod, ((lvl * 298) + 1550) * mod), "mom:vitakinesis.vitakin_health_power_drain", { actor = actor }, actor and { scope = "character", actor = actor } or nil)
            return true
        end
        hooks.call("mom:vitakinesis.vitakin_remove_health_power", { actor = actor })
        return false
    end,
})

local CURE_DISEASE_OPTS = {
    effect = "effect_vita_cure_disease",
    spell = "vita_cure_disease",
    knack_spell = "vita_cure_disease_knack",
    low_mult = 48, low_base = 1148, high_mult = 311, high_base = 2834,
    drain_hook = "mom:vitakinesis.vitakin_cure_disease_drain",
}

hooks.define({
    id = "mom:vitakinesis.vitakin_cure_disease_drain",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return psionics.maintain_channeled_power(helpers.resolve_actor(p), CURE_DISEASE_OPTS)
    end,
})

hooks.define({
    id = "mom:vitakinesis.vitakin_cure_disease_initiate",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "effect_vita_cure_disease") then
            helpers.msg("No disease is going to keep you down.", "good", actor)
            hooks.call("mom:psionic_maintenance.power_maintenance_plus_one", { actor = actor })
            helpers.add_effect(actor, "effect_vita_cure_disease", -1)
            local lvl = helpers.spell_level(actor, "vita_cure_disease") + helpers.spell_level(actor, "vita_cure_disease_knack")
            local mod = psionics.psionic_power_modifiers(actor)
            local scope = actor and { scope = "character", actor = actor } or nil
            hooks.schedule(helpers.rand_int(((lvl * 48) + 1148) * mod, ((lvl * 311) + 2834) * mod), "mom:vitakinesis.vitakin_cure_disease_drain", { actor = actor }, scope)
            hooks.schedule(helpers.rand_int(math.max(600 - (lvl * 5), 1), math.max(3600 - (lvl * 30), 1)), "mom:vitakinesis.vitakin_cure_disease_checks", { actor = actor }, scope)
            return true
        end
        hooks.call("mom:vitakinesis.vitakin_remove_cure_disease", { actor = actor })
        return false
    end,
})

local CONCENTRATED_OPTS = {
    effect = "effect_vita_concentrated_healing",
    spell = "vita_concentrated_healing",
    knack_spell = "vita_concentrated_healing_knack",
    difficulty = 2,
    exp_spell = "vita_slow_bleeding",
    low_mult = 73, low_base = 463, high_mult = 284, high_base = 1034,
    drain_hook = "mom:vitakinesis.vitakin_concentrated_healing_drain",
}

hooks.define({
    id = "mom:vitakinesis.vitakin_concentrated_healing_drain",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return psionics.maintain_channeled_power(helpers.resolve_actor(p), CONCENTRATED_OPTS)
    end,
})

hooks.define({
    id = "mom:vitakinesis.vitakin_concentrated_healing_initiate",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "effect_vita_concentrated_healing") then
            helpers.msg("Your injuries itch.", "good", actor)
            helpers.add_effect(actor, "effect_vita_concentrated_healing", -1)
            hooks.call("mom:psionic_maintenance.power_maintenance_plus_one", { actor = actor })
            hooks.call("mom:vitakinesis.vitakin_concentrated_healing_selector", { actor = actor })
            hooks.call("mom:vitakinesis.vitakin_remove_health_power", { actor = actor })
            local lvl = helpers.spell_level(actor, "vita_concentrated_healing") + helpers.spell_level(actor, "vita_concentrated_healing_knack")
            local mod = psionics.psionic_power_modifiers(actor)
            local scope = actor and { scope = "character", actor = actor } or nil
            hooks.schedule(helpers.rand_int(((lvl * 73) + 463) * mod, ((lvl * 284) + 1034) * mod), "mom:vitakinesis.vitakin_concentrated_healing_drain", { actor = actor }, scope)
            local derm_delay = 3600 - ((lvl * 60) * mod)
            hooks.schedule(helpers.rand_int(derm_delay, derm_delay), "mom:vitakinesis.vitakin_concentrated_healing_dermatik_check", { actor = actor }, scope)
            return true
        end
        hooks.call("mom:vitakinesis.vitakin_remove_concentrated_healing", { actor = actor })
        return false
    end,
})

hooks.define({
    id = "mom:vitakinesis.vitakin_no_need_for_sleep_drain",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "effect_vitakin_no_need_for_sleep") then
            return false
        end
        helpers.set_var(actor, "latest_channeled_power_difficulty", 7)
        hooks.call("mom:nether_attunement.psionics_gain_nether_attunement_2", { actor = actor })
        hooks.call("mom:psionic_maintenance.psi_maintenance_calorie_cost_calculator", { actor = actor })
        helpers.adjust_spell_exp(actor, "vita_no_need_for_sleep", psionics.psionic_power_experience_formula(actor), "+=")
        hooks.call("mom:psionic_maintenance.power_maintenance_concentration_check", { actor = actor })
        for _, amt in ipairs({ 250, 100, 50 }) do
            if helpers.char_val_extra(actor, "sleep_deprivation") >= amt then
                helpers.set_char_val_extra(actor, "sleep_deprivation", amt, "-=")
            end
        end
        local lvl = helpers.spell_level(actor, "vita_no_need_for_sleep")
        local mod = psionics.psionic_power_modifiers(actor)
        hooks.schedule(helpers.rand_int(((lvl * 210) + 1950) * mod, ((lvl * 590) + 4180) * mod), "mom:vitakinesis.vitakin_no_need_for_sleep_drain", { actor = actor }, actor and { scope = "character", actor = actor } or nil)
        return true
    end,
})

hooks.define({
    id = "mom:vitakinesis.vitakin_no_need_for_sleep_initiate",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "effect_vitakin_no_need_for_sleep") then
            helpers.msg("You blink suddenly.", "good", actor)
            helpers.add_effect(actor, "effect_vitakin_no_need_for_sleep", -1)
            hooks.call("mom:psionic_maintenance.power_maintenance_plus_one", { actor = actor })
            hooks.call("mom:telepathy.telepath_remove_telepathic_concentration", { actor = actor })
            local lvl = helpers.spell_level(actor, "vita_no_need_for_sleep")
            local mod = psionics.psionic_power_modifiers(actor)
            hooks.schedule(helpers.rand_int(((lvl * 210) + 1950) * mod, ((lvl * 590) + 4180) * mod), "mom:vitakinesis.vitakin_no_need_for_sleep_drain", { actor = actor }, actor and { scope = "character", actor = actor } or nil)
            return true
        end
        hooks.call("mom:vitakinesis.vitakin_remove_no_need_for_sleep", { actor = actor })
        return false
    end,
})

local SUPER_HEAL_OPTS = {
    effect = "effect_vita_super_heal",
    spell = "vita_super_heal",
    difficulty = 9,
    low_mult = 29, low_base = 146, high_mult = 110, high_base = 372,
    drain_hook = "mom:vitakinesis.vitakin_super_heal_drain",
}

hooks.define({
    id = "mom:vitakinesis.vitakin_super_heal_drain",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return psionics.maintain_channeled_power(helpers.resolve_actor(p), SUPER_HEAL_OPTS)
    end,
})

hooks.define({
    id = "mom:vitakinesis.vitakin_super_heal_effects",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        for _, vit in ipairs({ "redcells", "blood" }) do
            local cur = helpers.vitamin(actor, vit)
            if cur < 0 then
                helpers.adjust_vitamin(actor, vit, 150, "+=")
            end
            if cur < -1000 then
                helpers.adjust_vitamin(actor, vit, 500, "+=")
            end
            if cur < -10000 then
                helpers.adjust_vitamin(actor, vit, 2500, "+=")
            end
        end
        local heal_amt = math.max(1 * psionics.psionic_power_modifiers(actor), 1)
        for _, bp in ipairs(BODY_PARTS) do
            if helpers.char_hp(actor, bp, false) < helpers.char_hp(actor, bp, true) then
                helpers.set_char_hp(actor, bp, heal_amt, "+=")
            end
            if helpers.effect_intensity(actor, "bleed", bp) >= 1 then
                helpers.add_effect(actor, "bleed", 0, bp, -1)
            end
        end
        return true
    end,
})

hooks.define({
    id = "mom:vitakinesis.vita_super_heal_drain",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.adjust_calories(actor, helpers.rand_float(150, 650), "-=", true)
        helpers.adjust_vitamin(actor, "iron", helpers.rand_float(50, 200), "-=")
        helpers.adjust_vitamin(actor, "calcium", helpers.rand_float(100, 200), "-=")
        helpers.adjust_vitamin(actor, "vitC", helpers.rand_float(20, 60), "-=")
        helpers.set_char_val_extra(actor, "sleepiness", helpers.rand_float(2, 10), "+=")
        return true
    end,
})

hooks.define({
    id = "mom:vitakinesis.vitakin_super_heal_run_healing",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "effect_vita_super_heal") then
            return false
        end
        hooks.call("mom:vitakinesis.vitakin_super_heal_effects", { actor = actor })
        hooks.call("mom:vitakinesis.vita_super_heal_drain", { actor = actor })
        local sub = (helpers.spell_level(actor, "vita_super_heal") * 0.5) * psionics.psionic_power_modifiers(actor)
        hooks.schedule(helpers.rand_int(20 - math.min(sub, 17), 35 - math.min(sub, 28)), "mom:vitakinesis.vitakin_super_heal_run_healing", { actor = actor }, actor and { scope = "character", actor = actor } or nil)
        return true
    end,
})

hooks.define({
    id = "mom:vitakinesis.vitakin_super_heal_initiate",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "effect_vita_super_heal") then
            helpers.msg("You feel a sudden sensation of fatigue and your wounds itch.", "good", actor)
            hooks.call("mom:psionic_maintenance.power_maintenance_plus_one", { actor = actor })
            hooks.call("mom:psionic_maintenance.power_maintenance_plus_one", { actor = actor })
            helpers.add_effect(actor, "effect_vita_super_heal", -1)
            local lvl = helpers.spell_level(actor, "vita_super_heal")
            local mod = psionics.psionic_power_modifiers(actor)
            local sub = (lvl * 0.5) * mod
            local scope = actor and { scope = "character", actor = actor } or nil
            hooks.schedule(helpers.rand_int(20 - math.min(sub, 17), 35 - math.min(sub, 28)), "mom:vitakinesis.vitakin_super_heal_run_healing", { actor = actor }, scope)
            hooks.schedule(helpers.rand_int(((lvl * 29) + 146) * mod, ((lvl * 110) + 372) * mod), "mom:vitakinesis.vitakin_super_heal_drain", { actor = actor }, scope)
            return true
        end
        hooks.call("mom:vitakinesis.vitakin_remove_super_heal", { actor = actor })
        return false
    end,
})

hooks.define({
    id = "mom:vitakinesis.vitakin_return_from_death_drain",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "effect_vita_return_from_death") then
            return false
        end
        helpers.set_var(actor, "latest_channeled_power_difficulty", 10)
        hooks.call("mom:nether_attunement.psionics_gain_nether_attunement_2", { actor = actor })
        hooks.call("mom:psionic_maintenance.psi_maintenance_calorie_cost_calculator", { actor = actor })
        helpers.set_var(actor, "vitakin_return_from_death_kcal", helpers.char_need(actor, "stored_kcal"))
        helpers.adjust_spell_exp(actor, "vita_return_from_death", psionics.psionic_power_experience_formula(actor), "+=")
        hooks.call("mom:psionic_maintenance.power_maintenance_concentration_check", { actor = actor })
        local lvl = helpers.spell_level(actor, "vita_return_from_death")
        local mod = psionics.psionic_power_modifiers(actor)
        hooks.schedule(helpers.rand_int(((lvl * 962) + 3978) * mod, ((lvl * 2819) + 12360) * mod), "mom:vitakinesis.vitakin_return_from_death_drain", { actor = actor }, actor and { scope = "character", actor = actor } or nil)
        return true
    end,
})

hooks.define({
    id = "mom:vitakinesis.vitakin_return_from_death_initiate",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "effect_vita_return_from_death") then
            helpers.msg("You prepare yourself to return from near-death.", "good", actor)
            hooks.call("mom:psionic_maintenance.power_maintenance_plus_one", { actor = actor })
            helpers.set_var(actor, "vitakin_return_from_death_kcal", helpers.char_need(actor, "stored_kcal"))
            helpers.add_effect(actor, "effect_vita_return_from_death", -1)
            local lvl = helpers.spell_level(actor, "vita_return_from_death")
            local mod = psionics.psionic_power_modifiers(actor)
            hooks.schedule(helpers.rand_int(((lvl * 962) + 3978) * mod, ((lvl * 2819) + 12360) * mod), "mom:vitakinesis.vitakin_return_from_death_drain", { actor = actor }, actor and { scope = "character", actor = actor } or nil)
            return true
        end
        hooks.call("mom:vitakinesis.vitakin_remove_return_from_death", { actor = actor })
        return false
    end,
})

hooks.define({
    id = "mom:vitakinesis.vitakinesis_return_from_death_damage_tracker",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "effect_vita_return_from_death") then
            return false
        end
        for _, bp in ipairs({ "torso", "head", "arm_l", "arm_r", "leg_l", "leg_r" }) do
            local hp = helpers.char_hp(actor, bp, false)
            if hp > 0 then
                helpers.set_var(actor, "vitakinesis_return_from_death_hp_" .. bp, hp)
            end
        end
        return true
    end,
})

hooks.define({
    id = "mom:vitakinesis.vitakin_return_from_death_run_healing",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "effect_vita_super_heal_return_from_death") then
            return false
        end
        hooks.call("mom:vitakinesis.vitakin_super_heal_effects", { actor = actor })
        for _ = 1, 3 do
            hooks.call("mom:vitakinesis.vita_super_heal_drain", { actor = actor })
        end
        helpers.adjust_vitamin(actor, "vitamin_psionic_drain", helpers.rand_int(0, 10) + 2, "+=")
        local sub = (helpers.spell_level(actor, "vita_return_from_death") / 25) * psionics.psionic_power_modifiers(actor)
        hooks.schedule(helpers.rand_int(1, 3 - math.min(sub, 2)), "mom:vitakinesis.vitakin_return_from_death_run_healing", { actor = actor }, actor and { scope = "character", actor = actor } or nil)
        return true
    end,
})

hooks.define({
    id = "mom:vitakinesis.vitakinesis_return_from_death_start",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "effect_vita_return_from_death") then
            return false
        end
        helpers.adjust_calories(actor, helpers.var_num(actor, "vitakin_return_from_death_kcal") * 0.8, "=", true)
        helpers.set_char_hp(actor, "ALL_MINOR", 999, "=")
        for _, bp in ipairs({ "torso", "head", "arm_l", "arm_r", "leg_l", "leg_r" }) do
            helpers.set_char_hp(actor, bp, math.max(helpers.var_num(actor, "vitakinesis_return_from_death_hp_" .. bp), 10), "=")
        end
        helpers.adjust_vitamin(actor, "redcells", 0, "=")
        helpers.adjust_vitamin(actor, "bad_food", 0, "=")
        helpers.adjust_vitamin(actor, "blood", 0, "=")
        for _, ef in ipairs(RETURN_DEATH_CLEAR_EFFECTS) do
            helpers.remove_effect(actor, ef)
        end
        helpers.add_effect(actor, "effect_vita_super_heal_return_from_death", 20)
        local sub = (helpers.spell_level(actor, "vita_return_from_death") / 25) * psionics.psionic_power_modifiers(actor)
        hooks.schedule(helpers.rand_int(2 - math.min(sub, 1), 3 - math.min(sub, 2)), "mom:vitakinesis.vitakin_return_from_death_run_healing", { actor = actor }, actor and { scope = "character", actor = actor } or nil)
        helpers.add_effect(actor, "effect_vita_super_heal_pain_allayed", 300)
        return true
    end,
})

hooks.define({
    id = "mom:vitakinesis.vitakinesis_return_from_death",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "effect_vita_return_from_death") then
            return { prevent_death = false }
        end
        services.characters.prevent_death(actor)
        helpers.notice("As the wounds overtake you, you feel your powers go into overdrive.", actor)
        hooks.call("mom:vitakinesis.vitakinesis_return_from_death_start", { actor = actor })
        return { prevent_death = true }
    end,
})

hooks.define({
    id = "mom:vitakinesis.vitakin_sleep_experience",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "effect_vitakin_wakeful_resting") then
            return false
        end
        if helpers.char_val_extra(actor, "focus") >= 25 then
            helpers.set_char_val_extra(actor, "focus", helpers.rand_int(0, 10) + 5, "-=")
        end
        helpers.adjust_spell_exp(actor, "vita_sleeping_trance", psionics.psionic_power_experience_formula(actor), "+=")
        local lvl = helpers.spell_level(actor, "vita_sleeping_trance")
        hooks.schedule(helpers.rand_int(1800 - (lvl * 25), 3600 - (lvl * 50)), "mom:vitakinesis.vitakin_sleep_experience", { actor = actor }, actor and { scope = "character", actor = actor } or nil)
        return true
    end,
})

hooks.define({
    id = "mom:vitakinesis.vitakin_sleep",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if (helpers.char_need(actor, "sleepiness") + helpers.char_val_extra(actor, "sleep_deprivation")) >= 0 then
            helpers.assign_activity(actor, "ACT_VITAKIN_WAKEFUL_REST_MEDITATE", 30600)
            helpers.add_effect(actor, "effect_vitakin_wakeful_resting", 30600)
            local lvl = helpers.spell_level(actor, "vita_sleeping_trance")
            hooks.schedule(helpers.rand_int(1800 - (lvl * 25), 3600 - (lvl * 50)), "mom:vitakinesis.vitakin_sleep_experience", { actor = actor }, actor and { scope = "character", actor = actor } or nil)
            return true
        end
        helpers.msg("You're feeling refreshed and have no need to meditate.", "mixed", actor)
        return false
    end,
})

hooks.define({
    id = "mom:vitakinesis.vitakin_healing_trance_experience",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "effect_vitakin_healing_trance") then
            return false
        end
        if helpers.char_val_extra(actor, "focus") >= 25 then
            helpers.set_char_val_extra(actor, "focus", helpers.rand_int(0, 10) + 5, "-=")
        end
        helpers.adjust_spell_exp(actor, "vita_healing_trance", psionics.psionic_power_experience_formula(actor), "+=")
        local lvl = helpers.spell_level(actor, "vita_healing_trance")
        hooks.schedule(helpers.rand_int(900 - (lvl * 12), 1800 - (lvl * 25)), "mom:vitakinesis.vitakin_healing_trance_experience", { actor = actor }, actor and { scope = "character", actor = actor } or nil)
        return true
    end,
})

hooks.define({
    id = "mom:vitakinesis.vitakin_healing_trance_ongoing_kal_costs",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "effect_vitakin_healing_trance") then
            return false
        end
        helpers.set_var(actor, "latest_channeled_power_difficulty", 6)
        hooks.call("mom:psionic_maintenance.psi_maintenance_calorie_cost_calculator", { actor = actor })
        local lvl = helpers.spell_level(actor, "vita_healing_trance")
        hooks.schedule(helpers.rand_int(120 + (lvl * 12), 300 + (lvl * 48)), "mom:vitakinesis.vitakin_healing_trance_ongoing_kal_costs", { actor = actor }, actor and { scope = "character", actor = actor } or nil)
        return true
    end,
})

hooks.define({
    id = "mom:vitakinesis.vitakin_healing_trance",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.assign_activity(actor, "ACT_VITAKIN_HEALING_TRANCE_MEDITATE", 144000)
        helpers.add_effect(actor, "effect_vitakin_healing_trance", 144000)
        local lvl = helpers.spell_level(actor, "vita_healing_trance")
        local scope = actor and { scope = "character", actor = actor } or nil
        hooks.schedule(helpers.rand_int(180 + (lvl * 12), 900 + (lvl * 48)), "mom:vitakinesis.vitakin_healing_trance_ongoing_kal_costs", { actor = actor }, scope)
        hooks.schedule(helpers.rand_int(120 + (lvl * 2), 300 + (lvl * 5)), "mom:nether_attunement.vitakin_healing_trance_ongoing_nether_attunement", { actor = actor }, scope)
        hooks.schedule(helpers.rand_int(900 - (lvl * 12), 1800 - (lvl * 25)), "mom:vitakinesis.vitakin_healing_trance_experience", { actor = actor }, scope)
        return true
    end,
})

local VITA_KNACK_SPELLS = {
    "vita_health_power_knack",
    "vita_concentrated_healing_knack",
    "vita_remove_poison_knack",
    "vita_cure_disease_knack",
    "vita_banish_illness_knack",
}

hooks.define({
    id = "mom:vitakinesis.vitakin_matrix_boost",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if (helpers.has_trait(actor, "VITAKINETIC") == 1 or helpers.has_trait(actor, "PSYCHIC_KNACK") == 1)
            and helpers.wielded_has_flag(actor, "MATRIX_CRYSTAL_VITAKINESIS") then
            helpers.set_spell_adj(actor, "caster_level", "VITAKINETIC", "", "", 6, "=")
            for _, sp in ipairs(VITA_KNACK_SPELLS) do
                helpers.set_spell_adj(actor, "caster_level", "", sp, "", 6, "=")
            end
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:vitakinesis.powers_in_nether_check_vitakinesis_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return psionics.check_nether_matrix_crystal(helpers.resolve_actor(p), "MATRIX_CRYSTAL_VITAKINESIS")
    end,
})

hooks.define({
    id = "mom:vitakinesis.powers_in_nether_check_vitakinesis",
    kind = "action",
    params = { actor = "creature?", school = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_trait(actor, "VITAKINETIC") == 1
            and ((p and p.school) or "") == "VITAKINETIC"
            and (hooks.query("mom:nether_attunement.near_nether_related_location", { actor = actor })
                or hooks.query("mom:nether_attunement.you_are_in_nether_location", { actor = actor })) then
            hooks.call("mom:vitakinesis.powers_in_nether_check_vitakinesis_2", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:vitakinesis.psionics_vitakinetic_channeling_failure",
    kind = "action",
    params = { actor = "creature?", school = "string?", success = "any?", difficulty = "number?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local drain = helpers.vitamin(actor, "vitamin_psionic_drain")
        local diff = (p and p.difficulty) or 0
        local no_prof = not helpers.has_proficiency(actor, "prof_contemplation_vitakinesis")
        local failed_cast = (p and (p.success == false or p.success == 0)) == true
        local caught = hooks.query("mom:nether_attunement.caught_in_nether_weather", { actor = actor })
        local prob_num = (10 * math.max(1, ((diff - 1) - (helpers.skill_level(actor, "metaphysics") / 2)) * 15)) + drain
        if helpers.has_trait(actor, "VITAKINETIC") == 1
            and ((p and p.school) or "") == "VITAKINETIC"
            and ((drain >= 200 and no_prof) or failed_cast or caught)
            and helpers.prob(prob_num, 1000) then
            helpers.msg("Your powers rage out of control!", "bad", actor)
            hooks.call("mom:psionic_maintenance.end_psi_powers", { actor = actor })
            local ov_dur = (30 * (1 + (drain / 2))) * helpers.rand_float(1, diff)
            helpers.add_effect(actor, "psionic_overload", ov_dur)
            helpers.add_effect(actor, "effect_vitakin_overload", ov_dur)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:vitakinesis.mom_psychic_vampire_heal_hp",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        transition.call_eoc("EOC_perk_blood_drinking_heal_hp_check", { actor = actor }, { optional = true })
        return true
    end,
})

hooks.define({
    id = "mom:vitakinesis.mom_psychic_vampire_vitakinesis",
    kind = "action",
    params = { actor = "creature?", success = "any?", spell = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local ok = (p and (p.success == true or p.success == 1)) == true
        local sp = (p and p.spell) or ""
        if helpers.has_trait(actor, "MOM_PSYCHIC_VAMPIRE") == 1
            and ok
            and (sp == "vita_hurt_touch" or sp == "vita_attack_touch") then
            hooks.call("mom:vitakinesis.mom_psychic_vampire_heal_hp", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:vitakinesis.obsidian_ring_computer_vitakinesis_dialogue",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local npc = helpers.resolve_target(p)
        if npc and actor then
            services.npcs.open_dialogue(npc, actor)
        end
        return true
    end,
})
