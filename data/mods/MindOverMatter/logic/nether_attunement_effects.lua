-- Nether attunement weighted consequence dispatcher and individual consequence checks.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.helpers")
local psionics = require("logic.shared.psionics")
local weighted = require("logic.shared.weighted")
local services = ccb.services

local CONSEQUENCE_OUTCOMES = {
    { weight = 12, run = "mom:nether_attunement.drain_effect_check_headache" },
    { weight = 9,  run = "mom:nether_attunement.drain_effect_check_extra_attunement" },
    { weight = 6,  run = "mom:nether_attunement.nether_effect_check_cold_wind" },
    { weight = 6,  run = "mom:nether_attunement.drain_effect_check_health_change" },
    { weight = 9,  run = "mom:nether_attunement.nether_effect_check_vomit" },
    { weight = 12, run = "mom:nether_attunement.drain_effect_check_nosebleed" },
    { weight = 8,  run = "mom:nether_attunement.drain_effect_check_stamina_loss" },
    { weight = 6,  run = "mom:clairsentience.nether_effect_check_clair_blurred_sight" },
    { weight = 5,  run = "mom:nether_attunement.drain_effect_check_power_surge" },
    { weight = 5,  run = "mom:nether_attunement.drain_effect_check_sleepiness" },
    { weight = 9,  run = "mom:nether_attunement.nether_effect_check_attunement_raising_effect" },
    { weight = 7,  run = "mom:psionic_maintenance.nether_effect_check_weariness_extra_calorie_effect" },
    { weight = 9,  run = "mom:nether_attunement.nether_effect_check_feedback" },
    { weight = 6,  run = "mom:nether_attunement.nether_effect_check_observed" },
    { weight = 7,  run = "mom:pyrokinesis.nether_effect_check_pyrokinetic_fever" },
    { weight = 4,  run = "mom:teleportation_powers.nether_effect_check_teleportation_incorporeality" },
    { weight = 5,  run = "mom:teleportation_powers.drain_effect_check_teleport_lock" },
    { weight = 5,  run = "mom:biokinesis.nether_effect_check_biokin_metabolic_inversion" },
    { weight = 5,  run = "mom:electrokinesis.nether_effect_check_electrokinetic_power_drain" },
    { weight = 5,  run = "mom:nether_attunement.drain_effect_check_weakness" },
    { weight = 4,  run = "mom:pyrokinesis.nether_effect_check_pyrokinetic_fog" },
    { weight = 6,  run = "mom:nether_attunement.nether_effect_check_extra_kcal" },
    { weight = 6,  run = "mom:nether_attunement.nether_effect_check_mindshock_stun" },
    { weight = 8,  run = "mom:nether_attunement.nether_effect_check_attenuation" },
    { weight = 5,  run = "mom:nether_attunement.nether_effect_check_breathing" },
    { weight = 5,  run = "mom:nether_attunement.nether_effect_check_force_wave", args = function(a, p) return { actor = a, school = type(p) == "table" and p.school or "" } end },
    { weight = 4,  run = "mom:teleportation_gateways.nether_effect_check_teleport_misjump", args = function(a, p) return { actor = a, school = type(p) == "table" and p.school or "" } end },
    { weight = 3,  run = "mom:photokinesis.nether_effect_check_photokin_emp" },
    { weight = 3,  run = "mom:nether_attunement.nether_effect_check_nether_lightning" },
    { weight = 2,  run = "mom:nether_attunement.nether_effect_check_temporary_tear_in_reality" },
    { weight = 3,  run = "mom:nether_attunement.nether_effect_check_no_psionics" },
    { weight = 2,  run = "mom:teleportation_gateways.nether_effect_check_summon_hounds" },
    { weight = 2,  run = "mom:nether_attunement.nether_effect_check_mutation" },
    { weight = 1,  run = "mom:nether_attunement.nether_effect_check_rift" },
}

local NETHER_MUTATIONS = {
    "BADTEMPER", "INSOMNIA", "ANIMALDISCORD", "MOODSWINGS",
    "CHEMIMBALANCE", "SCHIZOPHRENIC", "JITTERY",
}

hooks.define({
    id = "mom:nether_attunement.psionics_nether_attunement_consequences",
    kind = "action",
    params = { actor = "creature?", school = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local drain = helpers.vitamin(actor, "vitamin_psionic_drain")
        if drain >= 15 or (drain >= 15 and helpers.has_trait(actor, "PSI_EXTENDED_CHANNELING_active") and helpers.prob(1, 4)) then
            weighted.pick_and_run(CONSEQUENCE_OUTCOMES, actor, p, hooks)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.psionics_nether_attunement_consequences_check_extended_2",
    kind = "action",
    params = { actor = "creature?", school = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.prob(helpers.effect_intensity(actor, "effect_disease_psionic_drain"), 15) then
            hooks.call("mom:nether_attunement.psionics_nether_attunement_consequences", { actor = actor, school = p and p.school or "" })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.psionics_nether_attunement_consequences_check_extended",
    kind = "action",
    params = { actor = "creature?", school = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local school = p and p.school or ""
        if helpers.has_trait(actor, "PSI_EXTENDED_CHANNELING_active") then
            hooks.call("mom:nether_attunement.psionics_nether_attunement_consequences_check_extended_2", { actor = actor, school = school })
            return true
        end
        hooks.call("mom:nether_attunement.psionics_nether_attunement_consequences", { actor = actor, school = school })
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.psionics_nether_attunement_consequences_setup",
    kind = "action",
    params = { actor = "creature?", school = "string?", difficulty = "number?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local school = p and p.school or ""
        if hooks.query("mom:nether_attunement.spellcasting_finish_trait_and_school_list", { actor = actor, school = school })
           and helpers.vitamin(actor, "vitamin_psionic_drain") >= 15 then
            helpers.set_var(actor, "latest_channeled_power_difficulty", (p and p.difficulty) or 0)
            hooks.call("mom:nether_attunement.psionics_nether_attunement_consequences_check_extended", { actor = actor, school = school })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.concentration_check_for_nether_attunement_backlash",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local drain = helpers.vitamin(actor, "vitamin_psionic_drain")
        if drain >= 15
           and helpers.vitamin(actor, "vitamin_maintained_powers") >= 1
           and helpers.prob(drain * psionics.concentration_nether_attunement_influences(actor), 2500) then
            helpers.msg("Your concentration wavers for just a moment.", "bad", actor)
            hooks.call("mom:nether_attunement.psionics_nether_attunement_consequences", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.mutation_gainer",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local ids = {}
        for i = 1, #NETHER_MUTATIONS do
            local g = helpers.safe_id("mutation", NETHER_MUTATIONS[i])
            if g then
                ids[#ids + 1] = g
            end
        end
        if actor and #ids > 0 then
            services.progression.grant_random_missing(actor, "mutation", ids)
        end
        return true
    end,
})

hooks.define({
    id = "mom:nether_attunement.reality_tear_checker",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local adj = 0
        if hooks.query("mom:nether_attunement.caught_in_nether_weather", {}) then
            adj = adj + 20
        end
        if hooks.query("mom:nether_attunement.you_are_in_nether_location", { actor = actor }) then
            adj = adj + 10
        end
        if hooks.query("mom:nether_attunement.near_nether_related_location", { actor = actor }) then
            adj = adj + 5
        end
        helpers.msg("Your adjusted chance is <context_val:reality_tear_adjustment>.", "debug", actor, nil, { reality_tear_adjustment = adj })
        local chance = (helpers.vitamin(actor, "vitamin_psionic_drain") / 25) + adj
        local lvl = math.floor(helpers.spell_level(actor, "teleport_reality_tear"))
        local spell_id = helpers.prob(chance, 100) and "teleport_reality_tear_permanent" or "teleport_reality_tear_temporary"
        helpers.cast_spell(actor, spell_id, false, { targeted = true, min_level = lvl })
        return true
    end,
})

hooks.define({
    id = "mom:nether_attunement.silent_one_detect_psionic_activity",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p, false)
        if actor == nil then
            return false
        end
        local target = helpers.resolve_target(p)
        if helpers.vitamin(actor, "vitamin_maintained_powers") >= 1
           or helpers.var_num(actor, "nether_conduit_repeated_channeling_value") >= 1 then
            helpers.set_char_val_extra(target, "anger", helpers.rand_int(0, 5) + 1, "+=")
            helpers.msg("The hairs rise on the back of your neck as you feel a sudden sense of menace.", "bad", actor)
        end
        if helpers.char_val_extra(target, "anger") > 20 then
            local loc = helpers.creature_pos(target)
            if loc then
                helpers.creature_cast_spell(target, "silent_one_polymorph_to_hostile", { target = loc })
            end
        end
        return true
    end,
})

hooks.define({
    id = "mom:nether_attunement.silent_one_detect_psionic_activity_aggressive",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p, false)
        if actor == nil then
            return false
        end
        local target = helpers.resolve_target(p)
        if helpers.vitamin(actor, "vitamin_maintained_powers") >= 1
           or helpers.var_num(actor, "nether_conduit_repeated_channeling_value") >= 1 then
            helpers.set_char_val_extra(target, "anger", helpers.rand_int(0, 10) + 2, "+=")
            helpers.msg("A chill aura emanates from the silent one.", "bad", actor)
        else
            helpers.set_char_val_extra(target, "anger", helpers.rand_int(0, 25) + 25, "-=")
        end
        return true
    end,
})

hooks.define({
    id = "mom:nether_attunement.silent_one_draining_power",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p, false)
        local target = helpers.resolve_target(p)
        if actor ~= nil then
            helpers.add_morale(actor, "morale_silent_one_drain", -5, -200, 86400, 43200)
            helpers.set_char_health(actor, helpers.rand_int(0, 10) + 5, "-=")
            if helpers.vitamin(actor, "vitamin_maintained_powers") >= 1 then
                helpers.adjust_calories(actor, helpers.rand_int(0, 125) + 250, "-=", false)
            else
                helpers.adjust_calories(actor, 125, "-=", false)
            end
            helpers.adjust_calories(actor, 125, "+=", false)
            helpers.msg("You feel a sudden wave of fatigue!", "bad", actor)
            helpers.set_char_val_extra(target, "anger", helpers.rand_int(0, 5) + 2, "-=")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.triffid_clear_discern_weakness",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.set_var(actor, "discern_weakness_clear_intelligence", 1.15)
        helpers.set_var(actor, "discern_weakness_clear_power_level", 4)
        helpers.set_var(actor, "nether_attunement_discern_weakness_scaling", 1.05)
        local mult = 4 * 1.15 * 1.05 -- uses saved vars next line via direct read for parity
        local intel = helpers.var_num(actor, "discern_weakness_clear_intelligence")
        local lvl = helpers.var_num(actor, "discern_weakness_clear_power_level")
        local scale = helpers.var_num(actor, "nether_attunement_discern_weakness_scaling")
        local _ = mult
        local lo = ((lvl * 1.5) + 13.5) * intel * scale
        local hi = ((lvl * 2.5) + 30) * intel * scale
        helpers.add_effect(actor, "effect_clair_weak_point", helpers.rand_float(lo, hi))
        return true
    end,
})

local function define_consequence(spec)
    hooks.define({
        id = spec.id,
        kind = "action",
        params = spec.params or { actor = "creature?" },
        run = function(p)
            local actor = helpers.resolve_actor(p)
            return psionics.run_drain_consequence(
                actor,
                p,
                spec.gate(actor, p),
                spec.prob,
                spec.apply,
                spec.include_torrential
            )
        end,
    })
end

local function drain_dur(drain, scale)
    return scale * helpers.rand_float(drain / 2, drain * 2)
end

local CONSEQUENCE_SPECS = {
    {
        id = "mom:nether_attunement.drain_effect_check_extra_attunement",
        gate = function(a) return helpers.vitamin(a, "vitamin_psionic_drain") >= 15 end,
        prob = function(d) return helpers.clamp(d - 75, 0, 75) + helpers.clamp((d * 2) - 150, 0, 145) + helpers.clamp((d * 3) - 225, 0, 75) + 20 end,
        apply = function(_, a)
            helpers.msg("You feel a strange tingling sensation.", "mixed", a)
            helpers.adjust_vitamin(a, "vitamin_psionic_drain", helpers.rand_int(0, 5) + 2, "+=")
        end,
    },
    {
        id = "mom:nether_attunement.drain_effect_check_headache",
        include_torrential = false,
        gate = function(a) return helpers.vitamin(a, "vitamin_psionic_drain") >= 15 end,
        prob = function(d) return helpers.clamp(d - 60, 0, 100) + helpers.clamp((d - 160) * 2.5, 0, 375) + 5 end,
        apply = function(d, a)
            helpers.msg("Your head begins to throb.", "bad", a)
            helpers.add_effect(a, "psionic_overload", drain_dur(d, 30))
        end,
    },
    {
        id = "mom:nether_attunement.drain_effect_check_health_change",
        gate = function(a) return helpers.vitamin(a, "vitamin_psionic_drain") >= 25 end,
        prob = function(d) return helpers.clamp(d - 70, 0, 50) + helpers.clamp((d - 120) * 2, 0, 310) + 15 end,
        apply = function(_, a)
            if helpers.rand_int(0, 2) >= 2 then
                helpers.set_char_health(a, helpers.rand_int(0, 25) + 5, "+=")
                helpers.msg("You feel filled with vigor.", "good", a)
            else
                helpers.set_char_health(a, helpers.rand_int(0, 25) + 5, "-=")
                helpers.msg("You feel drained of vitality.", "bad", a)
            end
        end,
    },
    {
        id = "mom:nether_attunement.drain_effect_check_nosebleed",
        gate = function(a) return helpers.vitamin(a, "vitamin_psionic_drain") >= 25 end,
        prob = function(d) return helpers.clamp((d - 60) * 1.25, 0, 112.5) + helpers.clamp((d - 150) * 2.5, 0, 372.5) + 10 end,
        apply = function(_, a)
            helpers.msg("Blood drips from your nose.", "bad", a)
            helpers.add_effect(a, "bleed", 300, "head", 1)
            helpers.set_char_hp(a, "head", 1, "-=")
        end,
    },
    {
        id = "mom:nether_attunement.drain_effect_check_power_surge",
        gate = function(a) return helpers.vitamin(a, "vitamin_psionic_drain") >= 85 or helpers.has_trait(a, "PSI_TORRENTIAL_CHANNELING_active") end,
        prob = function(d) return helpers.clamp((d - 120) * 2, 0, 120) + helpers.clamp((d - 180) * 3.5, 0, 250) + 15 end,
        apply = function(d, a)
            helpers.msg("You feel a surge of strength!", "good", a)
            helpers.add_effect(a, "effect_nether_attunement_power_surge", d * helpers.rand_float(1, 10))
        end,
    },
    {
        id = "mom:nether_attunement.drain_effect_check_sleepiness",
        gate = function(a) return helpers.vitamin(a, "vitamin_psionic_drain") >= 70 end,
        prob = function(d) return helpers.clamp((d * 1.5) - 125, 0, 75) + helpers.clamp((d - 175) * 4.5, 0, 225) + helpers.clamp((d - 225) * 6.5, 0, 300) + 20 end,
        apply = function(_, a)
            helpers.msg("You feel a sudden wave of exhaustion and stifle a yawn.", "bad", a)
            helpers.set_char_val_extra(a, "sleepiness", helpers.rand_float(30, 90), "+=")
        end,
    },
    {
        id = "mom:nether_attunement.drain_effect_check_stamina_loss",
        gate = function(a) return helpers.vitamin(a, "vitamin_psionic_drain") >= 50 end,
        prob = function(d) return helpers.clamp(d - 100, 0, 60) + helpers.clamp((d - 160) * 2, 0, 80) + helpers.clamp((d - 200) * 3, 0, 150) + 20 end,
        apply = function(_, a)
            helpers.msg("You feel a sudden wave of fatigue.", "bad", a)
            helpers.set_char_val_extra(a, "stamina", helpers.rand_float(3000, 9000), "-=")
        end,
    },
    {
        id = "mom:nether_attunement.drain_effect_check_weakness",
        gate = function(a) return helpers.vitamin(a, "vitamin_psionic_drain") >= 100 end,
        prob = function(d) return helpers.clamp((d - 150) * 2, 0, 140) + helpers.clamp((d - 220) * 5, 0, 300) + 20 end,
        apply = function(d, a)
            helpers.msg("Your muscles tremble and weaken.", "bad", a)
            helpers.add_effect(a, "effect_biokin_overload", drain_dur(d, 30))
        end,
    },
    {
        id = "mom:nether_attunement.nether_effect_check_attenuation",
        gate = function(a) return helpers.vitamin(a, "vitamin_psionic_drain") >= 125 or helpers.has_trait(a, "PSI_TORRENTIAL_CHANNELING_active") end,
        prob = function(d) return helpers.clamp((d - 160) * 1.5, 0, 75) + helpers.clamp((d - 210) * 3.5, 0, 300) + 40 end,
        apply = function(d, a)
            helpers.msg("The flow of Netherum energy resists your control.", "bad", a)
            helpers.add_effect(a, "effect_nether_attunement_attenuation", drain_dur(d, 30))
        end,
    },
    {
        id = "mom:nether_attunement.nether_effect_check_attunement_raising_effect",
        gate = function(a) return helpers.vitamin(a, "vitamin_psionic_drain") >= 70 end,
        prob = function(d) return helpers.clamp((d - 90) * 1.5, 0, 127.5) + helpers.clamp((d - 175) * 3, 0, 375) + 30 end,
        apply = function(d, a)
            helpers.msg("You feel a strange tingling sensation that does not go away.", "mixed", a)
            helpers.add_effect(a, "effect_nether_attunement_raiser", drain_dur(d, 600))
        end,
    },
    {
        id = "mom:nether_attunement.nether_effect_check_breathing",
        gate = function(a) return helpers.vitamin(a, "vitamin_psionic_drain") >= 100 end,
        prob = function(d) return helpers.clamp((d - 150) * 1.5, 0, 105) + helpers.clamp((d - 220) * 4, 0, 300) + 30 end,
        apply = function(d, a)
            helpers.msg("You gasp and your breath gives out.", "bad", a)
            helpers.add_effect(a, "effect_psi_reduced_breathing", drain_dur(d, 30))
        end,
    },
    {
        id = "mom:nether_attunement.nether_effect_check_cold_wind",
        gate = function(a) return helpers.vitamin(a, "vitamin_psionic_drain") >= 15 end,
        prob = function(d) return helpers.clamp(d - 50, 0, 80) + helpers.clamp((d - 130) * 2.5, 0, 375) + 30 end,
        apply = function(_, a)
            helpers.msg("The temperature suddenly drops!", "bad", a)
            helpers.cast_spell(a, "nether_attunement_cold_chill", false, { hit_self = true })
        end,
    },
    {
        id = "mom:nether_attunement.nether_effect_check_extra_kcal",
        gate = function(a) return helpers.vitamin(a, "vitamin_psionic_drain") >= 110 end,
        prob = function(d) return helpers.clamp((d - 150) * 2, 0, 60) + helpers.clamp((d - 180) * 4, 0, 300) + 40 end,
        apply = function(_, a)
            helpers.msg("As you unleash your powers, your stomach rumbles!", "bad", a)
            helpers.add_effect(a, "effect_nether_attunement_extra_kcal", 7200 + helpers.rand_int(0, 86400))
        end,
    },
    {
        id = "mom:nether_attunement.nether_effect_check_feedback",
        gate = function(a) return helpers.vitamin(a, "vitamin_psionic_drain") >= 100 end,
        prob = function(d) return helpers.clamp((d - 135) * 1.5, 0, 60) + helpers.clamp((d - 175) * 2.5, 0, 87.5) + helpers.clamp((d - 210) * 5, 0, 300) + 30 end,
        apply = function(d, a)
            helpers.msg("You feel a stabbing pain!", "good", a)
            if a then
                services.characters.adjust(a, { pain = math.floor(helpers.rand_int(0, 7) + 3) })
            end
            helpers.add_effect(a, "effect_nether_attunement_feedback", drain_dur(d, 120))
        end,
    },
    {
        id = "mom:nether_attunement.nether_effect_check_force_wave",
        params = { actor = "creature?", school = "string?" },
        gate = function(a, p) return (p and p.school) == "TELEKINETIC" and helpers.vitamin(a, "vitamin_psionic_drain") >= 125 end,
        prob = function(d) return helpers.clamp((d * 1.5) - 160, 0, 67.5) + helpers.clamp((d - 205) * 4.5, 0, 300) + 30 end,
        apply = function(_, a)
            helpers.msg("A soundless explosion hurls you off your feet.", "bad", a)
            helpers.cast_spell(a, "nether_attunement_everyone_downed", false, { hit_self = true })
        end,
    },
    {
        id = "mom:nether_attunement.nether_effect_check_hallucinations",
        gate = function(a) return helpers.vitamin(a, "vitamin_psionic_drain") >= 125 end,
        prob = function(d) return helpers.clamp(d - 160, 0, 50) + helpers.clamp((d - 210) * 3.5, 0, 160) + 10 end,
        apply = function(d, a)
            helpers.msg("You begin to feel a sudden sense of dread and paranoia!", "bad", a)
            helpers.add_effect(a, "hallu", drain_dur(d, 90))
        end,
    },
    {
        id = "mom:nether_attunement.nether_effect_check_mindshock_stun",
        gate = function(a) return helpers.vitamin(a, "vitamin_psionic_drain") >= 115 or helpers.has_trait(a, "PSI_TORRENTIAL_CHANNELING_active") end,
        prob = function(d) return helpers.clamp((d - 150) * 2, 0, 60) + helpers.clamp((d - 180) * 3.5, 0, 300) + 30 end,
        apply = function(d, a)
            helpers.msg("Power floods into your mind, washing away all other thought!", "bad", a)
            local dur = 2 + helpers.rand_int(0, helpers.round_half_away(d / 50))
            helpers.add_effect(a, "stunned", dur)
            helpers.add_effect(a, "psi_stunned", dur)
        end,
    },
    {
        id = "mom:nether_attunement.nether_effect_check_mutation",
        gate = function(a) return helpers.vitamin(a, "vitamin_psionic_drain") >= 235 end,
        prob = function(d) return helpers.clamp((d - 235) * 2, 0, 30) + 30 end,
        apply = function(_, a)
            hooks.call("mom:nether_attunement.mutation_gainer", { actor = a })
            helpers.msg("You feel an internal wrenching sensation.", "bad", a)
        end,
    },
    {
        id = "mom:nether_attunement.nether_effect_check_nether_lightning",
        gate = function(a) return helpers.vitamin(a, "vitamin_psionic_drain") >= 175 or helpers.has_trait(a, "PSI_TORRENTIAL_CHANNELING_active") end,
        prob = function(d) return helpers.clamp((d - 200) * 2, 0, 50) + helpers.clamp((d - 225) * 4.5, 0, 375) + 30 end,
        apply = function(_, a)
            helpers.msg("Crackling energy erupts all around you!", "bad", a)
            helpers.cast_spell(a, "nether_attunement_nether_lightning", false, nil)
        end,
    },
    {
        id = "mom:nether_attunement.nether_effect_check_no_psionics",
        gate = function(a) return helpers.vitamin(a, "vitamin_psionic_drain") >= 150 end,
        prob = function(d) return helpers.clamp((d * 1.5) - 200, 0, 37.5) + helpers.clamp((d - 225) * 5, 0, 300) + 20 end,
        apply = function(d, a)
            helpers.msg("The flow of Nether energy is suddenly cut off!", "bad", a)
            helpers.add_effect(a, "effect_psi_null_unbound", drain_dur(d, 180))
            helpers.add_effect(a, "effect_psi_neutralized", 2)
        end,
    },
    {
        id = "mom:nether_attunement.nether_effect_check_observed",
        gate = function(a) return (helpers.vitamin(a, "vitamin_psionic_drain") >= 75 or helpers.has_trait(a, "PSI_TORRENTIAL_CHANNELING_active")) and not helpers.has_trait(a, "PSI_EXTENDED_CHANNELING_active") end,
        prob = function(d) return helpers.clamp((d - 130) * 1.5, 0, 90) + helpers.clamp((d - 190) * 3, 0, 250) + 20 end,
        apply = function(d, a)
            helpers.msg("You feel like you're being watched.", "bad", a)
            local dur = (d * helpers.rand_float(150, 600)) + 86400
            helpers.add_effect(a, "psi_nether_attention", helpers.has_effect(a, "psi_nether_attention") and (dur / 4) or dur)
        end,
    },
    {
        id = "mom:nether_attunement.nether_effect_check_rift",
        gate = function(a) return (helpers.has_effect(a, "psi_nether_attention") or helpers.has_effect(a, "effect_nether_attunement_raiser")) and helpers.vitamin(a, "vitamin_psionic_drain") >= 235 end,
        prob = function(d) return helpers.clamp(d - 235, 0, 15) + 20 end,
        apply = function(_, a)
            local pos = helpers.creature_pos(a)
            helpers.add_field_area(pos, "fd_fatigue", { radius = 0, intensity = 3 })
            helpers.msg("The air around you twists and warps in on itself.", "bad", a)
        end,
    },
    {
        id = "mom:nether_attunement.nether_effect_check_temporary_tear_in_reality",
        gate = function(a) return helpers.vitamin(a, "vitamin_psionic_drain") >= 175 or helpers.has_trait(a, "PSI_TORRENTIAL_CHANNELING_active") end,
        prob = function(d) return helpers.clamp(d - 200, 0, 25) + helpers.clamp((d - 225) * 2, 0, 375) + 20 end,
        apply = function(_, a)
            local loc = helpers.find_location(a, { wopts = { min_radius = 1, max_radius = 3 } })
            helpers.add_field_area(loc, "fd_tear_in_reality_temporary", { radius = 0, intensity = 3 })
            helpers.msg("The nearby air cracks.", "bad", a)
        end,
    },
    {
        id = "mom:nether_attunement.nether_effect_check_vomit",
        gate = function(a) return helpers.vitamin(a, "vitamin_psionic_drain") >= 50 end,
        prob = function(d) return helpers.clamp((d - 80) * 1.25, 0, 87.5) + helpers.clamp((d - 150) * 2.5, 0, 300) + 20 end,
        apply = function(_, a)
            helpers.msg("As you unleash your powers, your stomach churns!", "bad", a)
            helpers.cast_spell(a, "nether_attunement_vomit", false, { hit_self = true })
        end,
    },
}

for i = 1, #CONSEQUENCE_SPECS do
    define_consequence(CONSEQUENCE_SPECS[i])
end

hooks.define({
    id = "mom:nether_attunement.raise_attunement_above_threshold",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.msg("As you unleash your powers, you feel a strange tingling sensation.", "mixed", actor)
        local diff = helpers.var_num(actor, "latest_channeled_power_difficulty")
        local maintained = helpers.vitamin(actor, "vitamin_maintained_powers")
        if helpers.has_effect(actor, "effect_noetic_resilience") or helpers.has_trait(actor, "PSI_EXTENDED_CHANNELING_active") then
            helpers.adjust_vitamin(actor, "vitamin_psionic_drain", helpers.rand_int(0, helpers.round_half_away(diff / 2)) + helpers.rand_int(0, maintained), "+=")
            return true
        end
        local scale = helpers.var_num(actor, "nether_attunement_power_scaling")
        helpers.adjust_vitamin(actor, "vitamin_psionic_drain", (helpers.rand_int(0, helpers.round_half_away(diff)) * scale) + helpers.rand_int(0, maintained), "+=")
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.raise_attunement_below_threshold",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.msg("As you unleash your powers, you feel a strange tingling sensation.", "mixed", actor)
        local maintained = helpers.vitamin(actor, "vitamin_maintained_powers")
        if helpers.has_effect(actor, "effect_noetic_resilience") or helpers.has_trait(actor, "PSI_EXTENDED_CHANNELING_active") then
            helpers.adjust_vitamin(actor, "vitamin_psionic_drain", helpers.rand_int(0, 1) + (helpers.rand_int(0, maintained) / 2), "+=")
            return true
        end
        helpers.adjust_vitamin(actor, "vitamin_psionic_drain", helpers.rand_int(0, 3) + (helpers.rand_int(0, maintained) / 2), "+=")
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.xe_raise_attunement_nether_sorcery_interaction",
    kind = "action",
    params = { actor = "creature?", difficulty = "number?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "effect_xe_nether_resonance_consequences") then
            local dur = (((p and p.difficulty) or 0) * 25) * helpers.rand_float(0.66, 1.33)
            if helpers.prob(dur, 1000) then
                helpers.add_effect(actor, "effect_xe_nether_resonance_consequences", dur)
            end
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.raise_attunement_above_threshold_checker",
    kind = "action",
    params = { actor = "creature?", difficulty = "number?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local diff = helpers.var_num(actor, "latest_channeled_power_difficulty")
        local conduit = helpers.var_num(actor, "nether_conduit_repeated_channeling_value")
        local maintained = helpers.vitamin(actor, "vitamin_maintained_powers")
        if helpers.prob((diff * diff) + conduit + (maintained * 3), 100) then
            hooks.call("mom:nether_attunement.raise_attunement_below_threshold", { actor = actor })
            hooks.call("mom:nether_attunement.xe_raise_attunement_nether_sorcery_interaction", { actor = actor, difficulty = p and p.difficulty or 0 })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.raise_attunement_below_threshold_checker",
    kind = "action",
    params = { actor = "creature?", difficulty = "number?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local diff = helpers.var_num(actor, "latest_channeled_power_difficulty")
        local conduit = helpers.var_num(actor, "nether_conduit_repeated_channeling_value")
        local maintained = helpers.vitamin(actor, "vitamin_maintained_powers")
        if helpers.prob((diff * diff) + (conduit / 3) + (maintained * 3), 100) then
            hooks.call("mom:nether_attunement.raise_attunement_below_threshold", { actor = actor })
            hooks.call("mom:nether_attunement.xe_raise_attunement_nether_sorcery_interaction", { actor = actor, difficulty = p and p.difficulty or 0 })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.psionics_gain_nether_attunement_scaling_check",
    kind = "action",
    params = { actor = "creature?", difficulty = "number?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.vitamin(actor, "vitamin_psionic_drain") < 15 then
            hooks.call("mom:nether_attunement.raise_attunement_below_threshold_checker", { actor = actor, difficulty = p and p.difficulty or 0 })
            return true
        end
        hooks.call("mom:nether_attunement.raise_attunement_above_threshold_checker", { actor = actor, difficulty = p and p.difficulty or 0 })
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.psionics_gain_nether_attunement",
    kind = "action",
    params = { actor = "creature?", school = "string?", difficulty = "number?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if hooks.query("mom:nether_attunement.spellcasting_finish_trait_and_school_list", { actor = actor, school = p and p.school or "" }) then
            if not helpers.has_effect(actor, "effect_no_nether_attunement_from_channel") then
                helpers.set_var(actor, "latest_channeled_power_difficulty", (p and p.difficulty) or 0)
                hooks.call("mom:nether_attunement.psionics_gain_nether_attunement_scaling_check", { actor = actor, difficulty = (p and p.difficulty) or 0 })
            end
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.psionics_gain_nether_attunement_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        hooks.call("mom:nether_attunement.perk_burning_bright_raise_attunement", { actor = actor })
        hooks.call("mom:nether_attunement.psionics_gain_nether_attunement_torrential_maintenance", { actor = actor })
        if helpers.vitamin(actor, "vitamin_psionic_drain") < 15 then
            hooks.call("mom:psionic_maintenance.raise_attunement_below_threshold_checker_maintenance", { actor = actor })
            return true
        end
        hooks.call("mom:psionic_maintenance.raise_attunement_above_threshold_checker_maintenance", { actor = actor })
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.concentration_in_nether_areas_attunement",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if hooks.query("mom:nether_attunement.near_nether_related_location", { actor = actor })
           or hooks.query("mom:nether_attunement.you_are_in_nether_location", { actor = actor }) then
            helpers.adjust_vitamin(actor, "vitamin_psionic_drain", helpers.rand_int(0, 2) + 1, "+=")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.psionics_nether_area_attention_check",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local diff = helpers.var_num(actor, "latest_channeled_power_difficulty")
        local conduit = helpers.var_num(actor, "nether_conduit_repeated_channeling_value")
        local cap = ((1 + psionics.nether_attune_difficulty_scaler(diff)) * 4) + (conduit * 12)
        if hooks.query("mom:portal_storm.condition_flag_portal_proof", { actor = actor })
           and helpers.prob(helpers.rand_int(0, helpers.round_half_away(cap)), 1000) then
            helpers.msg("The hairs stand up on the back of your neck.  You have a strong feeling that you're being watched.", "bad", actor)
            helpers.add_effect(actor, "psi_nether_attention", 604800)
            local inten = helpers.effect_intensity(actor, "psi_nether_attention")
            helpers.add_effect(
                actor,
                "effect_observed_rate_limiter",
                (3600 - (diff * helpers.rand_float(10, 200))) - (inten * helpers.rand_float(10, 200))
            )
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:nether_attunement.psionics_nether_area_check",
    kind = "action",
    params = { actor = "creature?", school = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "effect_observed_rate_limiter")
           and hooks.query("mom:nether_attunement.spellcasting_finish_trait_and_school_list", { actor = actor, school = p and p.school or "" })
           and (hooks.query("mom:nether_attunement.caught_in_nether_weather", {})
                or hooks.query("mom:nether_attunement.near_nether_related_location", { actor = actor })
                or hooks.query("mom:nether_attunement.you_are_in_nether_location", { actor = actor })) then
            hooks.call("mom:nether_attunement.psionics_nether_area_attention_check", { actor = actor })
            return true
        end
        return false
    end,
})
