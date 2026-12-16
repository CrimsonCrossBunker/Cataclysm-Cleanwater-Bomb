-- Biokinesis psionic powers, maintained channels, vitaminosis, and Nether checks.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.helpers")
local psionics = require("logic.shared.psionics")
local services = ccb.services

local BIOKIN_OVERCOME_PAIN_EFFECTS = {
    "effect_biokin_pkill_1",
    "effect_biokin_pkill_2",
    "effect_biokin_pkill_3",
    "effect_biokin_pkill_4",
    "effect_biokin_pkill_5",
    "effect_biokin_pkill_6",
    "effect_biokin_overcome_pain",
}

local BIOKIN_MOBILITY_ITEMS = {
    "biokin_enhance_mobility_item_1",
    "biokin_enhance_mobility_item_2",
    "biokin_enhance_mobility_item_3",
    "biokin_enhance_mobility_item_4",
    "biokin_enhance_mobility_item_5",
    "biokin_enhance_mobility_item_6",
}

local OVERCOME_PAIN_TIERS = {
    [0] = "effect_biokin_pkill_1",
    [4] = "effect_biokin_pkill_2",
    [8] = "effect_biokin_pkill_3",
    [12] = "effect_biokin_pkill_4",
    [16] = "effect_biokin_pkill_5",
    [20] = "effect_biokin_pkill_6",
}

hooks.define({
    id = "mom:biokinesis.biokin_overcome_pain_switcher",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local eff = OVERCOME_PAIN_TIERS[helpers.spell_level(actor, "biokin_overcome_pain")]
        if eff then
            helpers.add_effect(actor, eff, -1)
        end
        return true
    end,
})

local CHANNELED_POWERS = {
    {
        effect = "effect_biokin_breathe_skin",
        spell = "biokin_breathe_skin",
        difficulty = 2,
        low_mult = 36, low_base = 180, high_mult = 72, high_base = 540,
        drain_hook = "mom:biokinesis.biokin_breath_skin_drain",
        remove_hook = "mom:biokinesis.biokin_remove_breathe_skin",
        init_hook = "mom:biokinesis.biokin_breathe_skin_initiate",
        start_msg = "As you seal your lips, your chest still rises and falls.",
        remove_effect = "biokin_sealed_system",
    },
    {
        effect = "effect_biokin_climate_control",
        spell = "biokin_climate_control",
        difficulty = 4,
        low_mult = 180, low_base = 300, high_mult = 360, high_base = 600,
        drain_hook = "mom:biokinesis.biokin_climate_control_drain",
        remove_hook = "mom:biokinesis.biokin_remove_climate_control",
        init_hook = "mom:biokinesis.biokin_climate_control_initiate",
        start_msg = "You feel much more comfortable.",
        remove_effect = "biokin_sealed_system",
        remove_before_maintenance = true,
    },
    {
        effect = "effect_biokin_combat_dance",
        spell = "biokin_combat_dance",
        difficulty = 8,
        low_mult = 12, low_base = 40, high_mult = 59, high_base = 200,
        drain_hook = "mom:biokinesis.biokin_combat_dance_drain",
        remove_hook = "mom:biokinesis.biokin_remove_combat_dance",
        init_hook = "mom:biokinesis.biokin_combat_dance_initiate",
        start_msg = "A surge of power fills your body and you begin moving with terrible purpose!",
    },
    {
        effect = "effect_biokin_enhance_mobility",
        spell = "biokin_enhance_mobility",
        difficulty = 5,
        low_mult = 45, low_base = 300, high_mult = 120, high_base = 900,
        drain_hook = "mom:biokinesis.biokin_enhance_mobility_drain",
        remove_hook = "mom:biokinesis.biokin_remove_enhance_mobility",
        init_hook = "mom:biokinesis.biokin_enhance_mobility_initiate",
        start_msg = "Your gear doesn't seem to encumber you as much.",
        remove_before_maintenance = true,
        remove_items = BIOKIN_MOBILITY_ITEMS,
    },
    {
        effect = "effect_biokin_guided_evolution",
        spell = "biokin_guided_evolution",
        low_mult = 250, low_base = 2700, high_mult = 500, high_base = 6750,
        drain_hook = "mom:biokinesis.biokin_guided_evolution_drain",
        remove_hook = "mom:biokinesis.biokin_remove_guided_evolution",
        init_hook = "mom:biokinesis.biokin_guided_evolution_initiate",
        start_msg = "You begin targeting your future mutations.",
        maintenance = 2,
        remove_before_maintenance = true,
    },
    {
        effect = "effect_biokin_hammerhand",
        spell = "biokin_hammerhand",
        difficulty = 5,
        low_mult = 450, low_base = 1800, high_mult = 750, high_base = 5400,
        drain_hook = "mom:biokinesis.biokin_hammerhand_drain",
        remove_hook = "mom:biokinesis.biokin_remove_hammerhand",
        init_hook = "mom:biokinesis.biokin_hammerhand_initiate",
        start_msg = "You flex your fingers.",
        spawn_item = "biokin_hammerhand_item",
        remove_before_maintenance = true,
        remove_items = { "biokin_hammerhand_item" },
    },
    {
        effect = "effect_biokin_armor_skin",
        spell = "biokin_armor_skin",
        difficulty = 4,
        low_mult = 86, low_base = 356, high_mult = 244, high_base = 693,
        drain_hook = "mom:biokinesis.biokin_hardened_skin_drain",
        remove_hook = "mom:biokinesis.biokin_remove_hardened_skin",
        init_hook = "mom:biokinesis.biokin_hardened_skin_initiate",
        start_msg = "Your skin itches slightly and takes on a waxy appearance.",
    },
    {
        effect = "effect_biokin_metabolism_enhance",
        spell = "biokin_metabolism_enhance",
        difficulty = 7,
        low_mult = 250, low_base = 2700, high_mult = 500, high_base = 6750,
        drain_hook = "mom:biokinesis.biokin_metabolism_enhance_drain",
        remove_hook = "mom:biokinesis.biokin_remove_metabolism_enhance",
        init_hook = "mom:biokinesis.biokin_metabolism_enhance_initiate",
        start_msg = "You supercharge your metabolism.",
        remove_before_maintenance = true,
        on_tick = function(actor)
            helpers.set_char_val_extra(actor, "sleep_deprivation", 10, "-=")
        end,
    },
    {
        effect = "effect_biokin_overcome_pain",
        spell = "biokin_overcome_pain",
        difficulty = 1,
        low_mult = 20, low_base = 600, high_mult = 75, high_base = 2100,
        drain_hook = "mom:biokinesis.biokin_overcome_pain_drain",
        remove_hook = "mom:biokinesis.biokin_remove_overcome_pain",
        init_hook = "mom:biokinesis.biokin_pain_initiate",
        start_msg = "You breathe deeply and your pain lessens.",
        add_before_maintenance = true,
        remove_before_maintenance = true,
        remove_effects = BIOKIN_OVERCOME_PAIN_EFFECTS,
        on_start = function(actor)
            hooks.call("mom:biokinesis.biokin_overcome_pain_switcher", { actor = actor })
        end,
    },
    {
        effect = "effect_biokin_perfected_motion",
        spell = "biokin_perfected_motion",
        difficulty = 9,
        low_mult = 0.5, low_base = 5, high_mult = 1.1, high_base = 30,
        drain_hook = "mom:biokinesis.biokin_perfected_motion_drain",
        remove_hook = "mom:biokinesis.biokin_remove_perfected_motion",
        init_hook = "mom:biokinesis.biokin_perfected_motion_initiate",
        start_msg = "The world around you slows down to a crawl",
        maintenance = 2,
    },
    {
        effect = "effect_biokin_physical",
        spell = "biokin_physical_enhance",
        difficulty = 2,
        low_mult = 15, low_base = 90, high_mult = 90, high_base = 450,
        drain_hook = "mom:biokinesis.biokin_physical_enhance_drain",
        remove_hook = "mom:biokinesis.biokin_remove_physical_enhance",
        init_hook = "mom:biokinesis.biokin_physical_enhance_initiate",
        start_msg = "You enhance your physical prowess.",
    },
    {
        effect = "effect_biokin_reflex",
        spell = "biokin_reflex_enhance",
        difficulty = 6,
        low_mult = 15, low_base = 90, high_mult = 90, high_base = 450,
        drain_hook = "mom:biokinesis.biokin_reflex_enhance_drain",
        remove_hook = "mom:biokinesis.biokin_remove_reflex_enhance",
        init_hook = "mom:biokinesis.biokin_reflex_enhance_initiate",
        start_msg = "You enhance your speed and sensory prowess.",
    },
}

for i = 1, #CHANNELED_POWERS do
    local spec = CHANNELED_POWERS[i]
    hooks.define({
        id = spec.drain_hook,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = helpers.resolve_actor(p)
            local ok = psionics.maintain_channeled_power(actor, {
                effect = spec.effect,
                spell = spec.spell,
                difficulty = spec.difficulty,
                low_mult = spec.low_mult,
                low_base = spec.low_base,
                high_mult = spec.high_mult,
                high_base = spec.high_base,
                drain_hook = spec.drain_hook,
            })
            if ok and spec.on_tick then
                spec.on_tick(actor)
            end
            return ok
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
                maintenance = spec.maintenance,
                remove_before_maintenance = spec.remove_before_maintenance,
                remove_items = spec.remove_items,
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
                local started = psionics.start_channeled_power(actor, {
                    effect = spec.effect,
                    message = spec.start_msg,
                    remove_effect = spec.remove_effect,
                    spawn_item = spec.spawn_item,
                    maintenance = spec.maintenance,
                    add_before_maintenance = spec.add_before_maintenance,
                    spell = spec.spell,
                    low_mult = spec.low_mult,
                    low_base = spec.low_base,
                    high_mult = spec.high_mult,
                    high_base = spec.high_base,
                    drain_hook = spec.drain_hook,
                })
                if started and spec.on_start then
                    spec.on_start(actor)
                end
                return true
            end
            hooks.call(spec.remove_hook, { actor = actor })
            return false
        end,
    })
end

hooks.define({
    id = "mom:biokinesis.biokin_adrenaline_trigger",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "adrenaline") then
            helpers.add_effect(actor, "adrenaline", 450)
            return true
        end
        helpers.msg("You already have a surge of adrenaline in your system!", "mixed", actor)
        return false
    end,
})

hooks.define({
    id = "mom:biokinesis.biokin_change_appearance",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local target = helpers.resolve_target(p)
        if target then
            services.npcs.grooming.open_style(target, "hair")
            services.npcs.grooming.open_style(target, "beard")
            helpers.activate_item(target, actor, "change_appearance")
        end
        return true
    end,
})

hooks.define({
    id = "mom:biokinesis.biokin_hurricane_blows_move_cancel",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "effect_biokin_hurricane_blows")
           or helpers.has_effect(actor, "effect_biokin_hurricane_blows_2") then
            helpers.remove_effect(actor, "effect_biokin_hurricane_blows")
            helpers.remove_effect(actor, "effect_biokin_hurricane_blows_2")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:biokinesis.biokin_learning_guided_evolution",
    kind = "action",
    params = {},
    run = function(_)
        return true
    end,
})

hooks.define({
    id = "mom:biokinesis.biokin_loses_guided_evolution_backfire",
    kind = "action",
    params = { actor = "creature?", effect = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if (p and p.effect) == "effect_biokin_guided_evolution_backfire" then
            if actor then
                services.mutations.mutate(actor, 1, false)
            end
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:biokinesis.biokin_matrix_boost",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if (helpers.has_trait(actor, "BIOKINETIC") or helpers.has_trait(actor, "PSYCHIC_KNACK"))
           and helpers.wielded_has_flag(actor, "MATRIX_CRYSTAL_BIOKINESIS") then
            helpers.set_spell_adj(actor, "caster_level", "BIOKINETIC", "", "", 6, "=")
            helpers.set_spell_adj(actor, "caster_level", "", "biokin_flexibility_knack", "", 6, "=")
            helpers.set_spell_adj(actor, "caster_level", "", "biokin_adrenaline_knack", "", 6, "=")
            return true
        end
        return false
    end,
})

local VITAMINOSIS_SPECS = {
    { hook = "mom:biokinesis.biokin_vitaminosis_calcium", vit = "calcium" },
    { hook = "mom:biokinesis.biokin_vitaminosis_iron", vit = "iron" },
    { hook = "mom:biokinesis.biokin_vitaminosis_vitc", vit = "vitC" },
}

local function schedule_vitaminosis_nutrient(actor, hook_id)
    local lvl = helpers.spell_level(actor, "biokin_vitaminosis")
    local lo = math.max(0, 120 - (lvl * 2))
    local hi = math.max(0, 240 - (lvl * 2))
    hooks.schedule(helpers.rand_int(lo, hi), hook_id, { actor = actor }, actor and { scope = "character", actor = actor } or nil)
end

for i = 1, #VITAMINOSIS_SPECS do
    local vs = VITAMINOSIS_SPECS[i]
    hooks.define({
        id = vs.hook,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = helpers.resolve_actor(p)
            if helpers.has_effect(actor, "effect_biokin_vitaminosis") and helpers.vitamin(actor, vs.vit) <= -100 then
                helpers.adjust_vitamin(actor, vs.vit, 100, "+=")
                helpers.adjust_calories(actor, 200, "-=", false)
                schedule_vitaminosis_nutrient(actor, vs.hook)
                return true
            end
            return false
        end,
    })
end

hooks.define({
    id = "mom:biokinesis.biokin_vitaminosis_experience",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local cs = helpers.char_snap(actor)
        local kcal = (cs and cs.needs and cs.needs.stored_kcal) or 0
        if helpers.has_effect(actor, "effect_biokin_vitaminosis")
           and (helpers.vitamin(actor, "calcium") <= -100 or helpers.vitamin(actor, "iron") <= -100 or helpers.vitamin(actor, "vitC") <= -100)
           and kcal > 50000 then
            if helpers.char_val_extra(actor, "focus") >= 25 then
                helpers.set_char_val_extra(actor, "focus", helpers.rand_int(0, 10) + 5, "-=")
            end
            helpers.adjust_spell_exp(actor, "biokin_vitaminosis", psionics.psionic_power_experience_formula(actor), "+=")
            local lvl = helpers.spell_level(actor, "biokin_vitaminosis")
            hooks.schedule(
                helpers.rand_int(900 - (lvl * 12), 1800 - (lvl * 25)),
                "mom:biokinesis.biokin_vitaminosis_experience",
                { actor = actor },
                actor and { scope = "character", actor = actor } or nil
            )
            return true
        end
        if actor then
            services.activities.cancel(actor)
        end
        return false
    end,
})

hooks.define({
    id = "mom:biokinesis.biokin_vitaminosis",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.assign_activity(actor, "ACT_BIOKIN_VITAMINOSIS_MEDITATE", 144000)
        helpers.add_effect(actor, "effect_biokin_vitaminosis", 144000)
        for i = 1, #VITAMINOSIS_SPECS do
            schedule_vitaminosis_nutrient(actor, VITAMINOSIS_SPECS[i].hook)
        end
        local lvl = helpers.spell_level(actor, "biokin_vitaminosis")
        local scope = actor and { scope = "character", actor = actor } or nil
        hooks.schedule(helpers.rand_int(120 + (lvl * 2), 300 + (lvl * 5)), "mom:nether_attunement.biokin_vitaminosis_ongoing_nether_attunement", { actor = actor }, scope)
        hooks.schedule(helpers.rand_int(900 - (lvl * 12), 1800 - (lvl * 25)), "mom:biokinesis.biokin_vitaminosis_experience", { actor = actor }, scope)
        return true
    end,
})

hooks.define({
    id = "mom:biokinesis.nether_effect_check_biokin_metabolic_inversion",
    kind = "action",
    params = { actor = "creature?", school = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        return psionics.run_drain_consequence(
            actor,
            p,
            (p and p.school) == "BIOKINETIC" and helpers.vitamin(actor, "vitamin_psionic_drain") >= 85,
            function(drain, diff)
                return helpers.clamp(drain - 120, 0, 70) + helpers.clamp((drain - 190) * 2.5, 0, 375) + psionics.nether_attune_difficulty_scaler(diff) + 10
            end,
            function(drain)
                helpers.msg("Your throat and stomach feel warm.", "bad", actor)
                helpers.add_effect(actor, "effect_nether_attunement_biokinetic_inversion", 600 * helpers.rand_float(drain / 2, drain * 2))
            end,
            true
        )
    end,
})

hooks.define({
    id = "mom:biokinesis.obsidian_ring_computer_biokinesis_dialogue",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local target = helpers.resolve_target(p)
        if target then
            services.npcs.open_dialogue(target, actor)
        end
        return true
    end,
})

hooks.define({
    id = "mom:biokinesis.powers_in_nether_check_biokinesis_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return psionics.check_nether_matrix_crystal(helpers.resolve_actor(p), "MATRIX_CRYSTAL_BIOKINESIS")
    end,
})

hooks.define({
    id = "mom:biokinesis.powers_in_nether_check_biokinesis",
    kind = "action",
    params = { actor = "creature?", school = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_trait(actor, "BIOKINETIC")
           and (p and p.school) == "BIOKINETIC"
           and (hooks.query("mom:nether_attunement.near_nether_related_location", { actor = actor })
                or hooks.query("mom:nether_attunement.you_are_in_nether_location", { actor = actor })) then
            hooks.call("mom:biokinesis.powers_in_nether_check_biokinesis_2", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:biokinesis.psionics_biokinetic_channeling_failure",
    kind = "action",
    params = { actor = "creature?", school = "string?", success = "bool?", difficulty = "number?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local drain = helpers.vitamin(actor, "vitamin_psionic_drain")
        local diff = (p and p.difficulty) or 0
        if helpers.has_trait(actor, "BIOKINETIC")
           and (p and p.school) == "BIOKINETIC"
           and ((drain >= 200 and not helpers.has_proficiency(actor, "prof_contemplation_biokinesis"))
                or (p and p.success == false)
                or hooks.query("mom:nether_attunement.caught_in_nether_weather", {}))
           and helpers.prob((10 * math.max(1, ((diff - 1) - (helpers.skill_level(actor, "metaphysics") / 2)) * 15)) + drain, 1000) then
            helpers.msg("Your powers rage out of control!", "bad", actor)
            hooks.call("mom:psionic_maintenance.end_psi_powers", { actor = actor })
            local dur = (30 * (1 + (drain / 2))) * helpers.rand_float(1, diff)
            helpers.add_effect(actor, "psionic_overload", dur)
            helpers.add_effect(actor, "effect_biokin_overload", dur)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:biokinesis.perfected_motion_water_run_continuance",
    kind = "action",
    params = { actor = "creature?", movement_mode = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local mode = (p and p.movement_mode) or ""
        if helpers.char_terrain_has_flag(actor, "SWIMMABLE")
           and (mode == "walk" or mode == "crouch" or mode == "prone") then
            helpers.msg("You are moving too slowly and fall into the water.", "bad", actor)
            hooks.call("mom:biokinesis.biokin_remove_perfected_motion", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:biokinesis.perfected_motion_water_run",
    kind = "action",
    params = { actor = "creature?", movement_mode = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "effect_biokin_perfected_motion") then
            hooks.call("mom:biokinesis.perfected_motion_water_run_continuance", {
                actor = actor,
                movement_mode = (p and p.movement_mode) or "",
            })
            return true
        end
        return false
    end,
})
