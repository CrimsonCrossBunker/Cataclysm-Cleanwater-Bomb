-- Vitakinesis healing, illness banishment, concentrated healing, rad/mutagen/drug purge, and medical items.

local hooks = require("ccb_hooks")
local helpers = require("logic.shared.helpers")
local menus = require("logic.shared.menus")
local psionics = require("logic.shared.psionics")

local BANISH_ILLNESS_SPECS = {
    {
        id = "mom:vitakinesis.vitakin_banish_illness_minor",
        key = "minor",
        label = "Purge Minor Ailments",
        desc = "Attempt to cure your minor illnesses.",
        hotkey = "1",
        act = "ACT_VITAKIN_BANISH_ILLNESS_MINOR_AILMENT",
        dur = 7200,
        fail = "You're not sick.  There is nothing to cure.",
        can = function(a)
            return helpers.has_effect(a, "pre_common_cold")
                or helpers.has_effect(a, "common_cold")
                or helpers.has_effect(a, "pre_flu")
                or helpers.has_effect(a, "flu")
        end,
    },
    {
        id = "mom:vitakinesis.vitakin_banish_illness_asthma",
        key = "asthma",
        label = "Purge Asthma",
        desc = "Attempt to cure your asthma.",
        hotkey = "2",
        act = "ACT_VITAKIN_BANISH_ILLNESS_ASTHMA",
        dur = 21600,
        fail = "You don't have asthma.  There is no need to attempt to cure it.",
        can = function(a)
            return helpers.has_trait(a, "ASTHMA") or helpers.has_effect(a, "effect_asthma_disease_absorbed")
        end,
    },
    {
        id = "mom:vitakinesis.vitakin_banish_illness_chemimbalance",
        key = "chemimbalance",
        label = "Purge Chemical Imbalance",
        desc = "Attempt to cure your chemical imbalance.",
        hotkey = "3",
        act = "ACT_VITAKIN_BANISH_ILLNESS_CHEMIMBALANCE",
        dur = 28800,
        fail = "You don't have a chemical imbalance.  There is no need to attempt to cure it.",
        trait = "CHEMIMBALANCE",
    },
    {
        id = "mom:vitakinesis.vitakin_banish_illness_schizophrenic",
        key = "schizophrenic",
        label = "Purge Kaluptic Psychosis",
        desc = "Attempt to cure your kaluptic psychosis.",
        hotkey = "4",
        act = "ACT_VITAKIN_BANISH_ILLNESS_SCHIZOPHRENIC",
        dur = 36000,
        fail = "You don't have kaluptic psychosis.  There is no need to attempt to cure it.",
        trait = "SCHIZOPHRENIC",
    },
    {
        id = "mom:vitakinesis.vitakin_banish_illness_jittery",
        key = "jittery",
        label = "Purge Jitters",
        desc = "Attempt to cure your jitters.",
        hotkey = "5",
        act = "ACT_VITAKIN_BANISH_ILLNESS_JITTERY",
        dur = 18000,
        fail = "You don't have muscle jitters.  There is no need to attempt to cure it.",
        trait = "JITTERY",
    },
    {
        id = "mom:vitakinesis.vitakin_banish_illness_moodswings",
        key = "moodswings",
        label = "Purge Mood Swings",
        desc = "Attempt to cure your mood swings.",
        hotkey = "6",
        act = "ACT_VITAKIN_BANISH_ILLNESS_MOODSWINGS",
        dur = 25200,
        fail = "You don't have mood swings.  There is no need to attempt to cure it.",
        trait = "MOODSWINGS",
    },
    {
        id = "mom:vitakinesis.vitakin_banish_illness_weakening",
        key = "weakening",
        label = "Purge Wasting Sickness",
        desc = "Attempt to cure your weakening sickness.",
        hotkey = "7",
        act = "ACT_VITAKIN_BANISH_ILLNESS_WEAKENING",
        dur = 28800,
        fail = "You don't have a weakening sickness.  There is no need to attempt to cure it.",
        trait = "ROT1",
    },
    {
        id = "mom:vitakinesis.vitakin_banish_illness_narcoleptic",
        key = "narcoleptic",
        label = "Purge Narcolepsy",
        desc = "Attempt to cure your narcolepsy.  This meditation is extremely intensive, and is correspondingly more draining.",
        hotkey = "8",
        act = "ACT_VITAKIN_BANISH_ILLNESS_NARCOLEPTIC",
        dur = 7200,
        fail = "You don't have narcolepsy.  There is no need to attempt to cure it.",
        trait = "NARCOLEPTIC",
    },
    {
        id = "mom:vitakinesis.vitakin_banish_illness_seasonal_allergies",
        key = "seasonal_allergies",
        label = "Purge Seasonal Allergies",
        desc = "Attempt to cure your seasonal allergies.",
        hotkey = "9",
        act = "ACT_VITAKIN_BANISH_ILLNESS_SEASONAL_ALLERGIES",
        dur = 24000,
        fail = "You don't have seasonal allergies.  There is no need to attempt to cure it.",
        trait = "SEASONAL_ALLERGIES",
    },
    {
        id = "mom:vitakinesis.vitakin_banish_illness_seasonal_affective",
        key = "seasonal_affective",
        label = "Purge Seasonal Affective Disorder",
        desc = "Attempt to cure your seasonal affective disorder.",
        hotkey = "0",
        act = "ACT_VITAKIN_BANISH_ILLNESS_SEASONAL_AFFECTIVE",
        dur = 33000,
        fail = "You don't have seasonal affective disorder.  There is no need to attempt to cure it.",
        trait = "SEASONAL_AFFECTIVE",
    },
    {
        id = "mom:vitakinesis.vitakin_banish_illness_xe_vampirism",
        key = "xe_vampirism",
        label = "Purge Strange Blood Disorder",
        desc = "Attempt to cure your strange blood disorder.",
        hotkey = "A",
        act = "ACT_VITAKIN_BANISH_ILLNESS_XE_VAMPIRISM",
        dur = 36000,
        fail = "You don't have any odd blood disorders.  There is no need to attempt to cure them.",
        can = function(a)
            return helpers.is_mod_active("xedra_evolved") and helpers.has_effect(a, "vampire_virus")
        end,
    },
}

for i = 1, #BANISH_ILLNESS_SPECS do
    local spec = BANISH_ILLNESS_SPECS[i]
    local can_fn = spec.can or function(a) return helpers.has_trait(a, spec.trait) end

    hooks.define({
        id = spec.id .. ".can",
        kind = "query",
        params = { actor = "creature?" },
        run = function(p)
            return can_fn(helpers.resolve_actor(p))
        end,
    })

    hooks.define({
        id = spec.id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = helpers.resolve_actor(p)
            if can_fn(actor) then
                if spec.act then
                    helpers.assign_activity(actor, spec.act, spec.dur)
                end
                return true
            end
            if spec.fail then
                helpers.msg(spec.fail, "mixed", actor)
            end
            return false
        end,
    })
end

hooks.define({
    id = "mom:vitakinesis.vitakin_banish_illness_selector",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local choices = {}
        for i = 1, #BANISH_ILLNESS_SPECS do
            local spec = BANISH_ILLNESS_SPECS[i]
            choices[#choices + 1] = {
                id = spec.key,
                label = spec.label,
                description = spec.desc,
                hotkey = spec.hotkey,
                when = function(a) return hooks.query(spec.id .. ".can", { actor = a }) end,
                run = spec.id,
            }
        end
        choices[#choices + 1] = {
            id = "nevermind",
            label = "Nevermind",
            description = "Do nothing for now.",
            hotkey = "B",
        }
        menus.choose(actor, {
            title = "Select an option",
            allow_cancel = true,
            choices = choices,
        }, p)
        return true
    end,
})

local CONCENTRATED_PARTS = {
    {
        id = "mom:vitakinesis.vitakin_concentrated_healing_left_arm",
        key = "arm_l",
        label = "Left Arm",
        desc = "Concentrate healing wounds on the left arm.",
        hotkey = "1",
        penalties = { "head", "torso", "arm_r", "leg_r", "leg_l" },
    },
    {
        id = "mom:vitakinesis.vitakin_concentrated_healing_right_arm",
        key = "arm_r",
        label = "Right Arm",
        desc = "Concentrate healing wounds on the right arm.",
        hotkey = "2",
        penalties = { "head", "torso", "arm_l", "leg_r", "leg_l" },
    },
    {
        id = "mom:vitakinesis.vitakin_concentrated_healing_head",
        key = "head",
        label = "Head",
        desc = "Concentrate healing wounds on the head.",
        hotkey = "3",
        penalties = { "torso", "arm_r", "arm_l", "leg_r", "leg_l" },
    },
    {
        id = "mom:vitakinesis.vitakin_concentrated_healing_left_leg",
        key = "leg_l",
        label = "Left Leg",
        desc = "Concentrate healing wounds on the left leg.",
        hotkey = "4",
        penalties = { "head", "torso", "arm_r", "arm_l", "leg_r" },
    },
    {
        id = "mom:vitakinesis.vitakin_concentrated_healing_right_leg",
        key = "leg_r",
        label = "Right Leg",
        desc = "Concentrate healing wounds on the right leg.",
        hotkey = "5",
        penalties = { "head", "torso", "arm_r", "arm_l", "leg_l" },
    },
    {
        id = "mom:vitakinesis.vitakin_concentrated_healing_torso",
        key = "torso",
        label = "Torso",
        desc = "Concentrate healing wounds on the torso.",
        hotkey = "6",
        penalties = { "head", "arm_r", "arm_l", "leg_r", "leg_l" },
    },
}

for i = 1, #CONCENTRATED_PARTS do
    local part = CONCENTRATED_PARTS[i]
    hooks.define({
        id = part.id .. ".can",
        kind = "query",
        params = { actor = "creature?" },
        run = function(p)
            return helpers.has_effect(helpers.resolve_actor(p), "effect_vita_concentrated_healing")
        end,
    })

    hooks.define({
        id = part.id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = helpers.resolve_actor(p)
            if not helpers.has_effect(actor, "effect_vita_concentrated_healing") then
                return false
            end
            for _, bp in ipairs(part.penalties) do
                helpers.add_effect(actor, "effect_vita_concentrated_healing_penalty", -1, bp)
            end
            helpers.set_var(actor, "latest_concentrated_body_part", part.key)
            local lvl = helpers.spell_level(actor, "vita_concentrated_healing") + helpers.spell_level(actor, "vita_concentrated_healing_knack")
            local bonus = ((lvl * 1.5) + 2) * psionics.psionic_power_modifiers(actor)
            helpers.add_effect(actor, "effect_vita_concentrated_healing_bonus", -1, part.key, bonus)
            return true
        end,
    })
end

hooks.define({
    id = "mom:vitakinesis.vitakin_concentrated_healing_selector",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local choices = {}
        for i = 1, #CONCENTRATED_PARTS do
            local part = CONCENTRATED_PARTS[i]
            choices[#choices + 1] = {
                id = part.key,
                label = part.label,
                description = part.desc,
                hotkey = part.hotkey,
                show_disabled = true,
                enabled = function(a) return hooks.query(part.id .. ".can", { actor = a }) end,
                run = part.id,
            }
        end
        menus.choose(actor, {
            title = "Choose body part.",
            allow_cancel = false,
            choices = choices,
        }, p)
        return true
    end,
})

local DERMATIK_PARTS = { "head", "torso", "arm_r", "arm_l", "leg_r", "leg_l" }

local function has_dermatik(actor)
    if helpers.has_effect(actor, "dermatik") or helpers.has_effect(actor, "dermatik_visible") then
        return true
    end
    for _, bp in ipairs(DERMATIK_PARTS) do
        if helpers.has_effect(actor, "dermatik", bp) then
            return true
        end
    end
    return false
end

hooks.define({
    id = "mom:vitakinesis.vitakin_concentrated_healing_dermatik_check_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.prob(10 + (helpers.spell_level(actor, "vita_concentrated_healing") * 3), 100)
            and helpers.vitamin(actor, "dermatik_larva_size") <= 720
            and helpers.var_str(actor, "latest_concentrated_body_part", "") == helpers.global_str("IMPREGNATED_BODYPART", "") then
            helpers.adjust_vitamin(actor, "mutant_toxin", helpers.vitamin(actor, "dermatik_larva_size"), "+=")
            helpers.remove_effect(actor, "dermatik")
            helpers.remove_effect(actor, "dermatik_visible")
            helpers.adjust_vitamin(actor, "dermatik_larva_size", 0, "=")
            helpers.msg("You feel a severe itching sensation.", "mixed", actor)
            return true
        end
        local delay = 3600 - ((helpers.spell_level(actor, "vita_concentrated_healing") * 60) * psionics.psionic_power_modifiers(actor))
        hooks.schedule(helpers.rand_int(delay, delay), "mom:vitakinesis.vitakin_concentrated_healing_dermatik_check", { actor = actor }, actor and { scope = "character", actor = actor } or nil)
        return false
    end,
})

hooks.define({
    id = "mom:vitakinesis.vitakin_concentrated_healing_dermatik_check",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "effect_vita_concentrated_healing") and has_dermatik(actor) then
            hooks.call("mom:vitakinesis.vitakin_concentrated_healing_dermatik_check_2", { actor = actor })
            return true
        end
        return false
    end,
})

local function cure_disease_prob_check(actor, eff_a, eff_b, grant_eff)
    if (helpers.has_effect(actor, eff_a) or helpers.has_effect(actor, eff_b))
        and helpers.prob(10 + helpers.spell_level(actor, "vita_cure_disease") + helpers.spell_level(actor, "vita_cure_disease_knack"), 100) then
        helpers.add_effect(actor, grant_eff, 864000)
        return true
    end
    return false
end

hooks.define({
    id = "mom:vitakinesis.vitakin_cure_disease_vs_common_cold",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return cure_disease_prob_check(helpers.resolve_actor(p), "pre_common_cold", "common_cold", "effect_vita_health_common_cold_protection")
    end,
})

hooks.define({
    id = "mom:vitakinesis.vitakin_cure_disease_vs_flu",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return cure_disease_prob_check(helpers.resolve_actor(p), "pre_flu", "flu", "effect_vita_health_flu_protection")
    end,
})

hooks.define({
    id = "mom:vitakinesis.vitakin_cure_disease_vs_hay_fever",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "hay_fever") then
            helpers.msg("Your eyes burn and your nose is clogged with mucus.", "bad", actor)
            helpers.add_effect(actor, "severe_hay_fever", helpers.rand_int(0, 28800) + 600)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:vitakinesis.vitakin_cure_disease_checks",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "effect_vita_cure_disease") then
            return false
        end
        hooks.call("mom:vitakinesis.vitakin_cure_disease_vs_common_cold", { actor = actor })
        hooks.call("mom:vitakinesis.vitakin_cure_disease_vs_flu", { actor = actor })
        hooks.call("mom:vitakinesis.vitakin_cure_disease_vs_hay_fever", { actor = actor })
        local lvl = helpers.spell_level(actor, "vita_cure_disease") + helpers.spell_level(actor, "vita_cure_disease_knack")
        hooks.schedule(helpers.rand_int(math.max(600 - (lvl * 5), 1), math.max(3600 - (lvl * 30), 1)), "mom:vitakinesis.vitakin_cure_disease_checks", { actor = actor }, actor and { scope = "character", actor = actor } or nil)
        return true
    end,
})

for _, pre in ipairs({
    { id = "mom:vitakinesis.vitakin_health_power_vs_pre_common_cold", src = "pre_common_cold", dst = "effect_vita_health_common_cold_protection" },
    { id = "mom:vitakinesis.vitakin_health_power_vs_pre_conjunctivitis_bacteria", src = "pre_conjunctivitis_bacterial", dst = "effect_vita_health_conjunctivitis_bacterial_protection" },
    { id = "mom:vitakinesis.vitakin_health_power_vs_pre_conjunctivitis_viral", src = "pre_conjunctivitis_viral", dst = "effect_vita_health_conjunctivitis_viral_protection" },
    { id = "mom:vitakinesis.vitakin_health_power_vs_pre_flu", src = "pre_flu", dst = "effect_vita_health_flu_protection" },
}) do
    hooks.define({
        id = pre.id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = helpers.resolve_actor(p)
            if helpers.has_effect(actor, pre.src) and helpers.prob(10 + helpers.spell_level(actor, "vita_health_power"), 100) then
                helpers.add_effect(actor, pre.dst, 864000)
                return true
            end
            return false
        end,
    })
end

hooks.define({
    id = "mom:vitakinesis.vitakin_health_power_vs_disease_check",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "effect_vita_health")
            and (helpers.has_effect(actor, "pre_common_cold")
                or helpers.has_effect(actor, "pre_flu")
                or helpers.has_effect(actor, "pre_conjunctivitis_viral")
                or helpers.has_effect(actor, "pre_conjunctivitis_bacteria")) then
            -- Fallback check uses all four pre-disease effects preserved verbatim from legacy script:
        end
        if helpers.has_effect(actor, "effect_vita_health")
            and (helpers.has_effect(actor, "pre_common_cold")
                or helpers.has_effect(actor, "pre_flu")
                or helpers.has_effect(actor, "pre_conjunctivitis_viral")
                or helpers.has_effect(actor, "pre_conjunctivitis_bacterial")) then
            hooks.call("mom:vitakinesis.vitakin_health_power_vs_pre_common_cold", { actor = actor })
            hooks.call("mom:vitakinesis.vitakin_health_power_vs_pre_flu", { actor = actor })
            hooks.call("mom:vitakinesis.vitakin_health_power_vs_pre_conjunctivitis_viral", { actor = actor })
            hooks.call("mom:vitakinesis.vitakin_health_power_vs_pre_conjunctivitis_bacteria", { actor = actor })
            return true
        end
        return false
    end,
})

local POISON_LIMB_EFFECTS = { "poison", "badpoison" }
local DETOX_CLEAR_EFFECTS = {
    "poison", "badpoison", "venom_dmg", "venom_weaken",
    "venom_blind", "venom_pain", "paralyzepoison",
}

local function is_poisoned(actor)
    for _, ef in ipairs(DETOX_CLEAR_EFFECTS) do
        if helpers.has_effect(actor, ef) then
            return true
        end
    end
    for _, ef in ipairs(POISON_LIMB_EFFECTS) do
        for _, bp in ipairs(DERMATIK_PARTS) do
            if helpers.has_effect(actor, ef, bp) then
                return true
            end
        end
    end
    return false
end

hooks.define({
    id = "mom:vitakinesis.vitakin_dextoxification_toxicflesh_remove",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_trait(actor, "TOXICFLESH") then
            helpers.lose_trait(actor, "TOXICFLESH")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:vitakinesis.vitakin_dextoxification_toxicflesh",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_trait(actor, "TOXICFLESH") then
            helpers.grant_trait(actor, "TOXICFLESH")
            local lvl = helpers.spell_level(actor, "vita_remove_poison") + helpers.spell_level(actor, "vita_remove_poison_knack")
            local mod = psionics.psionic_power_modifiers(actor)
            hooks.schedule(helpers.rand_int(((lvl * 4) + 156) * mod, ((lvl * 32) + 418) * mod), "mom:vitakinesis.vitakin_dextoxification_toxicflesh_remove", { actor = actor }, actor and { scope = "character", actor = actor } or nil)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:vitakinesis.vitakin_dextoxification_check_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.msg("You begin to sweat.", "mixed", actor)
        if actor then
            require("ccb").services.characters.add_wet(actor, 8)
        end
        hooks.call("mom:vitakinesis.vitakin_dextoxification_toxicflesh", { actor = actor })
        for _, ef in ipairs(DETOX_CLEAR_EFFECTS) do
            helpers.remove_effect(actor, ef, "ALL")
        end
        return true
    end,
})

hooks.define({
    id = "mom:vitakinesis.vitakin_dextoxification_check_1",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if is_poisoned(actor) then
            helpers.msg("Your skin tingles as the poison begins to work its way out of your body.", "mixed", actor)
            local power = (helpers.spell_level(actor, "vita_remove_poison") + helpers.spell_level(actor, "vita_remove_poison_knack")) * psionics.psionic_power_modifiers(actor)
            hooks.schedule(helpers.rand_int(math.max(15 - power, 1), math.max(120 - (power * 2), 1)), "mom:vitakinesis.vitakin_dextoxification_check_2", { actor = actor }, actor and { scope = "character", actor = actor } or nil)
            return true
        end
        helpers.msg("You're not suffering from poisoning and have nothing to detoxify.", "good", actor)
        return false
    end,
})

local MUTAGEN_VITAMINS = {
    "mutagen", "mutagen_alpha", "mutagen_batrachian", "mutagen_beast",
    "mutagen_bird", "mutagen_cattle", "mutagen_cephalopod", "mutagen_chelator",
    "mutagen_chimera", "mutagen_crustacean", "mutagen_elfa", "mutagen_feline",
    "mutagen_fish", "mutagen_gastropod", "mutagen_human", "mutagen_insect",
    "mutagen_lizard", "mutagen_lupine", "mutagen_medical", "mutagen_mouse",
    "mutagen_plant", "mutagen_rabbit", "mutagen_raptor", "mutagen_rat",
    "mutagen_slime", "mutagen_spider", "mutagen_troglobite", "mutagen_ursine",
    "mutagenic_slurry", "mutant_toxin",
}

local DRUG_VITAMINS = {
    "vit_betablocker", "vit_bloodthinner", "vit_ibuprofen",
    "vit_mme", "ethanol", "BAC",
}

hooks.define({
    id = "mom:vitakinesis.vitakin_mutagen_purge",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        for _, vit in ipairs(MUTAGEN_VITAMINS) do
            helpers.adjust_vitamin(actor, vit, 0, "=")
        end
        return true
    end,
})

hooks.define({
    id = "mom:vitakinesis.vitakin_drug_purge",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        for _, vit in ipairs(DRUG_VITAMINS) do
            helpers.adjust_vitamin(actor, vit, 0, "=")
        end
        return true
    end,
})

hooks.define({
    id = "mom:vitakinesis.mom_aea_blood_purge",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        for _, vit in ipairs({ "iron", "vitC", "calcium" }) do
            if helpers.vitamin(actor, vit) > 0 then
                helpers.adjust_vitamin(actor, vit, 0, "=")
            end
        end
        hooks.call("mom:vitakinesis.vitakin_mutagen_purge", { actor = actor })
        hooks.call("mom:vitakinesis.vitakin_drug_purge", { actor = actor })
        return true
    end,
})

hooks.define({
    id = "mom:vitakinesis.vitakin_blood_purge",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        hooks.call("mom:vitakinesis.vitakin_mutagen_purge", { actor = actor })
        hooks.call("mom:vitakinesis.vitakin_drug_purge", { actor = actor })
        return true
    end,
})

local RAD_TIERS = {
    { id = "mom:vitakinesis.vitakin_rad_purge", min_rad = 500, dur = 15000, side = 6, drain = "psionic_drained_difficulty_seven", next_id = "mom:vitakinesis.vitakin_rad_purge_2" },
    { id = "mom:vitakinesis.vitakin_rad_purge_2", min_rad = 251, max_rad = 499, dur = 7500, side = 5, drain = "psionic_drained_difficulty_six", next_id = "mom:vitakinesis.vitakin_rad_purge_3" },
    { id = "mom:vitakinesis.vitakin_rad_purge_3", min_rad = 125, max_rad = 249, dur = 3900, side = 4, drain = "psionic_drained_difficulty_five", next_id = "mom:vitakinesis.vitakin_rad_purge_4" },
    { id = "mom:vitakinesis.vitakin_rad_purge_4", min_rad = 60, max_rad = 124, dur = 1800, side = 3, drain = "psionic_drained_difficulty_four", next_id = "mom:vitakinesis.vitakin_rad_purge_5" },
    { id = "mom:vitakinesis.vitakin_rad_purge_5", min_rad = 30, max_rad = 59, dur = 900, side = 2, drain = "psionic_drained_difficulty_three", next_id = "mom:vitakinesis.vitakin_rad_purge_6" },
    { id = "mom:vitakinesis.vitakin_rad_purge_6", min_rad = 1, max_rad = 29, dur = 420, side = 1, drain = "psionic_drained_difficulty_two" },
}

for i = 1, #RAD_TIERS do
    local t = RAD_TIERS[i]
    hooks.define({
        id = t.id,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = helpers.resolve_actor(p)
            local rad = helpers.char_need(actor, "radiation")
            if rad >= t.min_rad and (t.max_rad == nil or rad <= t.max_rad) then
                helpers.add_effect(actor, "effect_vitakin_purge_rads", t.dur)
                helpers.add_effect(actor, "effect_vitakin_purge_rads_sideeffects", t.dur, nil, t.side)
                helpers.cast_spell(actor, t.drain, false, { hit_self = true })
                return true
            end
            if t.next_id then
                hooks.call(t.next_id, { actor = actor })
            else
                helpers.msg("You have no radiation in your body, and so no need to do anything.", "good", actor)
            end
            return false
        end,
    })
end

local HEAL_ITEM_TIERS = {
    { kind = "bleeding", tier = "01", level = 0, spell = "vita_stop_bleeding_01", item_id = "vita_bandage_01" },
    { kind = "bleeding", tier = "02", level = 6, spell = "vita_stop_bleeding_02", item_id = "vita_bandages_02" },
    { kind = "bleeding", tier = "03", level = 12, spell = "vita_stop_bleeding_03", item_id = "vita_bandages_03" },
    { kind = "infection", tier = "01", level = 0, spell = "vita_stop_infection_01", item_id = "vita_disinfectant_01" },
    { kind = "infection", tier = "02", level = 6, spell = "vita_stop_infection_02", item_id = "vita_disinfectant_02" },
    { kind = "infection", tier = "03", level = 12, spell = "vita_stop_infection_03", item_id = "vita_disinfectant_03" },
}

for i = 1, #HEAL_ITEM_TIERS do
    local spec = HEAL_ITEM_TIERS[i]
    local item_hook = string.format("mom:vitakinesis.vitakin_stop_%s_item_%s", spec.kind, spec.tier)
    local act_hook = item_hook .. "_activate"

    hooks.define({
        id = act_hook,
        kind = "action",
        params = { actor = "creature?", target_item = "item?" },
        run = function(p)
            helpers.activate_item(helpers.resolve_item(p), helpers.resolve_actor(p), "heal")
            return true
        end,
    })

    hooks.define({
        id = item_hook,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = helpers.resolve_actor(p)
            helpers.run_inv_items(actor, {
                mode = "random",
                id = spec.item_id,
                on_item = function(item)
                    hooks.call(act_hook, { actor = actor, target_item = item })
                end,
            })
            return true
        end,
    })
end

hooks.define({
    id = "mom:vitakinesis.vitakin_stop_bleeding_eoc",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local lvl = helpers.spell_level(actor, "vita_stop_bleeding")
        local tier = (lvl == 0 and "01") or (lvl == 6 and "02") or (lvl == 12 and "03")
        if tier then
            helpers.cast_spell(actor, "vita_stop_bleeding_" .. tier, false)
            hooks.call("mom:vitakinesis.vitakin_stop_bleeding_item_" .. tier, { actor = actor })
        end
        return true
    end,
})

hooks.define({
    id = "mom:vitakinesis.vitakin_stop_infection_switch",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local lvl = helpers.spell_level(actor, "vita_stop_infection")
        local tier = (lvl == 0 and "01") or (lvl == 6 and "02") or (lvl == 12 and "03")
        if tier then
            helpers.cast_spell(actor, "vita_stop_infection_" .. tier, false)
            hooks.call("mom:vitakinesis.vitakin_stop_infection_item_" .. tier, { actor = actor })
        end
        return true
    end,
})
