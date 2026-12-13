--- Passive combat, survival, portal-storm, and status-effect perk hooks.
local ccb = require("ccb")
local hooks = require("ccb_hooks")
local transition = require("ccb_hooks_transition")
local helpers = require("logic.shared.helpers")
local services = ccb.services

local PORTAL_WEATHER = {
    distant_portal_storm = true,
    portal_storm = true,
    close_portal_storm = true,
}

local PORTAL_MUTATORS = {
    {
        hook_id = "bombastic_perks:perk_combat.perk_portal_storm_bird_mutator",
        trait = "perk_portal_storm_mutator_bird",
        vitamin = "mutagen_bird",
        deact_key = "eoc_deact:EOC_PERK_PORTAL_STORM_BIRD_MUTATOR",
        legacy_due_key = "__ccb_recurring_8491237123844516254",
    },
    {
        hook_id = "bombastic_perks:perk_combat.perk_portal_storm_feline_mutator",
        trait = "perk_portal_storm_mutator_feline",
        vitamin = "mutagen_feline",
        deact_key = "eoc_deact:EOC_PERK_PORTAL_STORM_FELINE_MUTATOR",
        legacy_due_key = "__ccb_recurring_11618427618410009278",
    },
    {
        hook_id = "bombastic_perks:perk_combat.perk_portal_storm_insect_mutator",
        trait = "perk_portal_storm_mutator_insect",
        vitamin = "mutagen_insect",
        deact_key = "eoc_deact:EOC_PERK_PORTAL_STORM_INSECT_MUTATOR",
        legacy_due_key = "__ccb_recurring_3736279910096287620",
    },
    {
        hook_id = "bombastic_perks:perk_combat.perk_portal_storm_lupine_mutator",
        trait = "perk_portal_storm_mutator_lupine",
        vitamin = "mutagen_lupine",
        deact_key = "eoc_deact:EOC_PERK_PORTAL_STORM_LUPINE_MUTATOR",
        legacy_due_key = "__ccb_recurring_10098019630550496666",
    },
    {
        hook_id = "bombastic_perks:perk_combat.perk_portal_storm_plant_mutator",
        trait = "perk_portal_storm_mutator_plant",
        vitamin = "mutagen_plant",
        deact_key = "eoc_deact:EOC_PERK_PORTAL_STORM_PLANT_MUTATOR",
        legacy_due_key = "__ccb_recurring_2390943137774038868",
    },
    {
        hook_id = "bombastic_perks:perk_combat.perk_portal_storm_spider_mutator",
        trait = "perk_portal_storm_mutator_spider",
        vitamin = "mutagen_spider",
        deact_key = "eoc_deact:EOC_PERK_PORTAL_STORM_SPIDER_MUTATOR",
        legacy_due_key = "__ccb_recurring_10161581701633582546",
    },
}

local SOUP_ITEMS = {
    mre_chickennoodle = true,
    soup_chicken = true,
    soup_instant_chicken_noodle_prepared = true,
}

local HEAL_LIMBS = { "torso", "head", "arm_l", "arm_r", "leg_l", "leg_r" }

local POISON_EFFECTS = {
    "poison",
    "badpoison",
    "venom_dmg",
    "venom_weaken",
    "venom_blind",
    "venom_pain",
    "paralyzepoison",
}

local SECOND_CHANCE_CLEAR_EFFECTS = {
    "onfire",
    "dazed",
    "downed",
    "bleed",
    "blind",
    "deaf",
    "stunned",
}

local function portal_mutator_interval(_)
    return services.random.native_int(300, 1800)
end

local function can_trigger_portal_conditions(actor)
    if not PORTAL_WEATHER[helpers.weather_id()] then
        return false
    end
    local snap = helpers.char_snap(actor)
    if not (snap and snap.creature and snap.creature.outside == true) then
        return false
    end
    return transition.test_eoc("EOC_PORTAL_STORM_CONDITION_FLAG_PORTAL_PROOF", { actor = actor }) == true
end

local function run_portal_mutator(actor, cfg)
    if not services.random.native_probability(1, 3) then
        return false
    end
    helpers.msg("Your whole body pulses in time with the raging storm.", "info", actor)
    helpers.adjust_vitamin(actor, cfg.vitamin, 2500)
    helpers.adjust_vitamin(actor, "mutagen", 1000)
    if actor then
        services.mutations.mutate(actor, 0, true)
    end
    helpers.adjust_vitamin(actor, cfg.vitamin, -2500)
    helpers.adjust_vitamin(actor, "mutagen", -1000)
    return true
end

local function can_absit_holy_symbol(p)
    local actor = helpers.resolve_actor(p.actor)
    return helpers.has_trait(actor, "perk_absit_invidia")
        and p.effect == "taint"
        and helpers.has_worn_flag(actor, "ANTI_EVIL_EYE_GEAR")
end

local function can_early_to_rise(p)
    local actor = helpers.resolve_actor(p.actor)
    local hour = (services.turn() % 86400) / 3600
    return helpers.has_trait(actor, "perk_early_to_rise") and (hour >= 4 or hour <= 7)
end

local function can_quick_recovery(p)
    return helpers.has_trait(helpers.resolve_actor(p.actor), "perk_quick_recovery") and p.effect == "downed"
end

local function has_firstest_aid(p)
    return helpers.has_trait(helpers.resolve_actor(p.actor), "perk_firstest_aid")
end

local function can_soup_for_soul(p)
    return helpers.has_trait(helpers.resolve_actor(p.actor), "perk_soup_healing") and SOUP_ITEMS[p.itype] == true
end

local function can_uncanny_dodge(p)
    local actor = helpers.resolve_actor(p.actor)
    return helpers.has_trait(actor, "perk_situational_uncanny_dodge")
        and not helpers.has_effect(actor, "effect_perk_situational_uncanny_dodge_remover")
end

local function has_twice_shy(p)
    return helpers.has_trait(helpers.resolve_actor(p.actor), "perk_twice_shy")
end

local function can_undying_loyalty(p)
    local actor = helpers.resolve_actor(p.actor)
    if not helpers.has_trait(actor, "perk_undying_loyalty")
        or helpers.has_effect(actor, "effect_perk_undying_loyalty_self")
        or helpers.has_any_trait(actor, { "PRED1", "PRED2", "PRED3", "PRED4", "SAPIOVORE" })
        or helpers.chars_nearby(actor, 15, "allies") <= 0 then
        return false
    end
    local head_max = helpers.char_hp(actor, "head", true)
    local torso_max = helpers.char_hp(actor, "torso", true)
    local head_low = head_max > 0 and (helpers.char_hp(actor, "head", false) / head_max) <= 0.5
    local torso_low = torso_max > 0 and (helpers.char_hp(actor, "torso", false) / torso_max) <= 0.5
    return head_low or torso_low
end

local function has_vengeful(p)
    return helpers.has_trait(helpers.resolve_actor(p.actor), "perk_vengeful")
end

local function has_second_chance(p)
    return helpers.has_trait(helpers.resolve_actor(p.actor), "perk_second_chance")
end

for _, cfg in ipairs(PORTAL_MUTATORS) do
    hooks.define {
        id = cfg.hook_id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = helpers.resolve_actor(p.actor)
            if not helpers.has_trait(actor, cfg.trait) then
                if actor then
                    services.variables.set(actor, cfg.deact_key, 1)
                end
                return false
            end
            if not can_trigger_portal_conditions(actor) then
                return false
            end
            return run_portal_mutator(actor, cfg)
        end,
    }
    hooks.every {
        id = cfg.hook_id,
        scope = "character",
        interval = portal_mutator_interval,
        deact_key = cfg.deact_key,
        legacy_due_key = cfg.legacy_due_key,
        avatar_only = true,
    }
end

hooks.define {
    id = "bombastic_perks:perk_combat.absit_invidia_holy_symbol",
    kind = "action",
    params = { actor = "character?", effect = "string?" },
    when = can_absit_holy_symbol,
    run = function(p)
        if not can_absit_holy_symbol(p) then
            return false
        end
        helpers.remove_effect(helpers.resolve_actor(p.actor), "taint")
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.absit_invidia_salt",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local actor = helpers.resolve_actor(p.actor)
        if helpers.has_trait(actor, "perk_absit_invidia") then
            helpers.remove_effect(actor, "taint")
            helpers.msg("You toss the salt over your shoulder and mutter under your breath the words that you remember from your childhood.", "mixed", actor)
            return true
        end
        helpers.msg("You toss the salt over your shoulder.  Hey, any luck you can get, right?", "mixed", actor)
        return false
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.early_to_rise",
    kind = "action",
    params = { actor = "character?" },
    when = can_early_to_rise,
    run = function(p)
        if not can_early_to_rise(p) then
            return false
        end
        helpers.add_morale(helpers.resolve_actor(p.actor), "morale_perk_early_to_rise", 20, 20, 21600, 10800)
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.perk_moonstruck",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p.actor)
        if not helpers.has_trait(actor, "perk_moonstruck") then
            if actor then
                services.variables.set(actor, "eoc_deact:EOC_PERK_MOONSTRUCK", 1)
            end
            return false
        end
        local phase = helpers.moon_phase()
        if phase == 0 or phase == 3 or phase == 4 or phase == 7 then
            helpers.remove_effect(actor, "effect_perk_moonstruck_full")
            helpers.remove_effect(actor, "effect_perk_moonstruck_waxing")
            helpers.remove_effect(actor, "effect_perk_moonstruck_new")
        end
        if phase == 0 then
            helpers.add_effect(actor, "effect_perk_moonstruck_new", 7200)
        elseif phase == 3 then
            helpers.add_effect(actor, "effect_perk_moonstruck_waxing", 7200)
        elseif phase == 4 then
            helpers.add_effect(actor, "effect_perk_moonstruck_full", 7200)
        end
        return true
    end,
}

hooks.every {
    id = "bombastic_perks:perk_combat.perk_moonstruck",
    scope = "character",
    interval = 3600,
    deact_key = "eoc_deact:EOC_PERK_MOONSTRUCK",
    legacy_due_key = "__ccb_recurring_4654093412666838152",
    avatar_only = true,
}

hooks.define {
    id = "bombastic_perks:perk_combat.perk_quick_recovery_init",
    kind = "action",
    params = { actor = "creature?", effect = "string?" },
    when = can_quick_recovery,
    run = function(p)
        if not can_quick_recovery(p) then
            return false
        end
        if not services.random.native_probability(3, 4) then
            return false
        end
        helpers.remove_effect(helpers.resolve_actor(p.actor), "downed")
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.perk_firstest_aid",
    kind = "action",
    params = { actor = "creature?" },
    when = has_firstest_aid,
    run = function(p)
        if not has_firstest_aid(p) then
            return false
        end
        local actor = helpers.resolve_actor(p.actor)
        helpers.remove_effect(actor, "effect_perk_firstest_aid")
        helpers.add_effect(actor, "effect_perk_firstest_aid", 120)
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.perk_soup_for_soul_effects",
    kind = "action",
    params = { actor = "creature?", itype = "string?" },
    when = can_soup_for_soul,
    run = function(p)
        if not can_soup_for_soul(p) then
            return false
        end
        local actor = helpers.resolve_actor(p.actor)
        if actor then
            services.characters.adjust(actor, { pain = -5 })
        end
        for _, bp in ipairs(HEAL_LIMBS) do
            helpers.set_char_hp(actor, bp, 3 + services.random.native_int(0, 4), "+=")
        end
        if not helpers.has_effect(actor, "effect_perk_soul_for_soul_sickness_blocker") then
            helpers.add_effect(actor, "effect_perk_soul_for_soul_sickness_blocker", 864000)
        end
        for _, eff_id in ipairs(POISON_EFFECTS) do
            helpers.remove_effect(actor, eff_id)
        end
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.perk_situational_uncanny_dodge_take_damage",
    kind = "action",
    params = { actor = "creature?" },
    when = can_uncanny_dodge,
    run = function(p)
        if not can_uncanny_dodge(p) then
            return false
        end
        local actor = helpers.resolve_actor(p.actor)
        local duration = (180 + services.random.native_int(0, 120)) + ((helpers.skill_level(actor, "dodge") - 8) * -30)
        helpers.add_effect(actor, "effect_perk_situational_uncanny_dodge_remover", duration)
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.perk_twice_shy_take_damage",
    kind = "action",
    params = { actor = "creature?" },
    when = has_twice_shy,
    run = function(p)
        if not has_twice_shy(p) then
            return false
        end
        helpers.add_effect(helpers.resolve_actor(p.actor), "effect_perk_twice_shy", 5)
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.perk_undying_loyalty",
    kind = "action",
    params = { actor = "creature?" },
    when = can_undying_loyalty,
    run = function(p)
        if not can_undying_loyalty(p) then
            return false
        end
        local actor = helpers.resolve_actor(p.actor)
        local spell_gid = helpers.safe_id("spell", "perk_undying_loyalty_spell")
        if actor and spell_gid then
            services.characters.cast_spell(actor, spell_gid)
        end
        helpers.add_effect(actor, "effect_perk_undying_loyalty_self", 300)
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.perk_vengeful_take_damage",
    kind = "action",
    params = { actor = "creature?" },
    when = has_vengeful,
    run = function(p)
        if not has_vengeful(p) then
            return false
        end
        helpers.add_effect(helpers.resolve_actor(p.actor), "effect_perk_vengeful", 2)
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.perk_second_chance_prevention_activate",
    kind = "action",
    params = { actor = "creature?" },
    when = has_second_chance,
    run = function(p)
        if not has_second_chance(p) then
            return false
        end
        local actor = helpers.resolve_actor(p.actor)
        local snap = helpers.char_snap(actor)
        local pain = (snap and snap.creature and snap.creature.pain) or 0
        if actor then
            services.characters.adjust(actor, { pain = math.floor(-pain) })
        end
        helpers.set_char_hp(actor, "ALL_MINOR", 999)
        for _, bp in ipairs(HEAL_LIMBS) do
            helpers.set_char_hp(actor, bp, math.max(helpers.char_hp(actor, bp, false), 10))
        end
        for _, eff_id in ipairs(SECOND_CHANCE_CLEAR_EFFECTS) do
            helpers.remove_effect(actor, eff_id)
        end
        helpers.grant_trait(actor, "perk_second_chance_limiter")
        helpers.add_effect(actor, "effect_perk_second_chance", 5)
        return true
    end,
}

hooks.define {
    id = "bombastic_perks:perk_combat.perk_second_chance_prevention",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p.actor)
        if helpers.has_trait(actor, "perk_second_chance") and not helpers.has_trait(actor, "perk_second_chance_limiter") then
            helpers.notice("As the wounds overtake you, you feel a surge of inner strength.", actor)
            hooks.call("bombastic_perks:perk_combat.perk_second_chance_prevention_activate", { actor = actor })
            if actor then
                services.characters.prevent_death(actor)
            end
            return { prevent_death = true }
        end
        return { prevent_death = false }
    end,
}
