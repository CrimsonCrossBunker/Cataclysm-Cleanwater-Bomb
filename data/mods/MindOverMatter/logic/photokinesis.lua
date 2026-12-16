-- Photokinesis psionic powers, maintained channels, light army, food sterilization, and Nether checks.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.helpers")
local psionics = require("logic.shared.psionics")
local services = ccb.services

local PHOTOKIN_CAMO_TRAITS = {
    "PHOTOKINETIC_CAMOUFLAGE_1",
    "PHOTOKINETIC_CAMOUFLAGE_2",
    "PHOTOKINETIC_CAMOUFLAGE_3",
    "PHOTOKINETIC_CAMOUFLAGE_4",
    "PHOTOKINETIC_CAMOUFLAGE_5",
    "PHOTOKINETIC_CAMOUFLAGE_6",
}

local PHOTOKIN_HIDE_UGLY_TRAITS = {
    "PHOTOKIN_HIDE_UGLY_01",
    "PHOTOKIN_HIDE_UGLY_02",
    "PHOTOKIN_HIDE_UGLY_03",
    "PHOTOKIN_HIDE_UGLY_04",
    "PHOTOKIN_HIDE_UGLY_05",
    "PHOTOKIN_HIDE_UGLY_06",
}

local GODCO_MUTATION_THRESHOLDS = {
    "THRESH_LIZARD", "THRESH_GASTROPOD", "THRESH_BIRD", "THRESH_FISH",
    "THRESH_BEAST", "THRESH_FELINE", "THRESH_LUPINE", "THRESH_URSINE",
    "THRESH_CATTLE", "THRESH_INSECT", "THRESH_PLANT", "THRESH_SLIME",
    "THRESH_TROGLOBITE", "THRESH_CEPHALOPOD", "THRESH_SPIDER", "THRESH_RAT",
    "THRESH_ELPHA", "THRESH_ELFA", "THRESH_CHIMERA", "THRESH_RAPTOR",
    "THRESH_BATRACHIAN", "THRESH_MOUSE", "THRESH_MARLOSS", "THRESH_MYCUS",
    "THRESH_CRUSTACEAN",
}

local PHOTOKIN_RADIO_ITEMS = {
    "item_photokinetic_radio",
    "item_photokinetic_radio_on",
}

hooks.define({
    id = "mom:photokinesis.photokin_hide_ugly_grant_godco_vars",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_any_trait(actor, GODCO_MUTATION_THRESHOLDS) then
            helpers.set_var(actor, "dialogue_godco_godco_notalk_to_u", "yes")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:photokinesis.photokin_hide_ugly_remove_godco_vars",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_any_trait(actor, GODCO_MUTATION_THRESHOLDS) then
            helpers.set_var(actor, "dialogue_godco_godco_notalk_to_u", nil)
            return true
        end
        return false
    end,
})

local STANDARD_CHANNELED = {
    {
        effect = "effect_photokin_blinding_glare",
        spell = "photokinetic_blinding_glare",
        difficulty = 7,
        low_mult = 11, low_base = 59, high_mult = 47, high_base = 178,
        drain_hook = "mom:photokinesis.photokin_blinding_glare_drain",
        remove_hook = "mom:photokinesis.photokin_remove_blinding_glare",
        init_hook = "mom:photokinesis.photokin_blinding_glare_initiate",
        start_msg = "You begin glowing as brightly as the sun!",
        add_before_maintenance = true,
    },
    {
        effect = "effect_photokin_camouflage",
        spell = "photokinetic_camouflage",
        knack_spell = "photokinetic_camouflage_knack",
        low_mult = 48, low_base = 690, high_mult = 113, high_base = 1430,
        drain_hook = "mom:photokinesis.photokin_camouflage_drain",
        remove_hook = "mom:photokinesis.photokin_remove_camouflage",
        init_hook = "mom:photokinesis.photokin_camouflage_initiate",
        start_msg = "You twist nearby light to help conceal you from distant observers.",
        add_before_maintenance = true,
        remove_before_maintenance = true,
        lose_traits = PHOTOKIN_CAMO_TRAITS,
    },
    {
        effect = "effect_photokin_hide_ugly",
        spell = "photokinetic_hide_ugly",
        knack_spell = "photokinetic_hide_ugly_knack",
        low_mult = 22, low_base = 450, high_mult = 55, high_base = 890,
        drain_hook = "mom:photokinesis.photokin_hide_ugly_drain",
        remove_hook = "mom:photokinesis.photokin_remove_hide_ugly",
        init_hook = "mom:photokinesis.photokin_hide_ugly_initiate",
        start_msg = "You shroud your true form behind unassuming illusions.",
        lose_traits = PHOTOKIN_HIDE_UGLY_TRAITS,
        on_start = function(a)
            hooks.call("mom:photokinesis.photokin_hide_ugly_remove_godco_vars", { actor = a })
        end,
        on_remove = function(a)
            hooks.call("mom:photokinesis.photokin_hide_ugly_grant_godco_vars", { actor = a })
        end,
    },
    {
        effect = "effect_photokin_invisibility",
        spell = "photokinetic_invisibility",
        difficulty = 6,
        low_mult = 6, low_base = 16, high_mult = 23, high_base = 42,
        drain_hook = "mom:photokinesis.photokin_invisibility_drain",
        remove_hook = "mom:photokinesis.photokin_remove_invisibility",
        init_hook = "mom:photokinesis.photokin_invisibility_initiate",
        start_msg = "Suddenly, the world around you seems like it's on the other side of the surface of water.",
        add_before_maintenance = true,
    },
    {
        effect = "effect_photokin_dodge",
        spell = "photokinetic_light_dodge",
        difficulty = 2,
        low_mult = 13, low_base = 28, high_mult = 27, high_base = 125,
        drain_hook = "mom:photokinesis.photokin_light_dodge_drain",
        remove_hook = "mom:photokinesis.photokin_remove_light_dodge",
        init_hook = "mom:photokinesis.photokin_light_dodge_initiate",
        start_msg = "You are surrounded by shifting illusions.",
        add_before_maintenance = true,
    },
    {
        effect = "effect_photokin_light_local",
        spell = "photokinetic_light_local",
        difficulty = 1,
        low_mult = 260, low_base = 1560, high_mult = 870, high_base = 3420,
        drain_hook = "mom:photokinesis.photokin_light_local_drain",
        remove_hook = "mom:photokinesis.photokin_remove_light_local",
        init_hook = "mom:photokinesis.photokin_light_local_initiate",
        start_msg = "A soft glow springs up around you.",
        add_before_maintenance = true,
    },
    {
        effect = "effect_photokinetic_radio",
        spell = "photokinetic_radio",
        knack_spell = "photokinetic_radio_knack",
        low_mult = 126, low_base = 1456, high_mult = 772, high_base = 5220,
        drain_hook = "mom:photokinesis.photokin_radio_drain",
        remove_hook = "mom:photokinesis.photokin_remove_radio",
        init_hook = "mom:photokinesis.photokin_radio_initiate",
        start_msg = "You attune your senses to passing radio waves.",
        add_before_maintenance = true,
        spawn_item = "item_photokinetic_radio_on",
        remove_items = PHOTOKIN_RADIO_ITEMS,
    },
    {
        effect = "effect_photokin_light_barrier",
        spell = "photokinetic_rad_immunity",
        difficulty = 3,
        low_mult = 18, low_base = 370, high_mult = 182, high_base = 810,
        drain_hook = "mom:photokinesis.photokin_rad_immunity_drain",
        remove_hook = "mom:photokinesis.photokin_remove_rad_immunity",
        init_hook = "mom:photokinesis.photokin_rad_immunity_initiate",
        start_msg = "The air around you shimmers as an invisible barrier of light forms around you.",
        remove_before_maintenance = true,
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
            local actor = helpers.resolve_actor(p)
            local ok = psionics.end_channeled_power(actor, {
                effect = spec.effect,
                remove_before_maintenance = spec.remove_before_maintenance,
                lose_traits = spec.lose_traits,
                remove_items = spec.remove_items,
            })
            if ok and spec.on_remove then
                spec.on_remove(actor)
            end
            return ok
        end,
    })

    hooks.define({
        id = spec.init_hook,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = helpers.resolve_actor(p)
            if not helpers.has_effect(actor, spec.effect) then
                local ok = psionics.start_channeled_power(actor, {
                    effect = spec.effect,
                    message = spec.start_msg,
                    add_before_maintenance = spec.add_before_maintenance,
                    spawn_item = spec.spawn_item,
                    spell = spec.spell,
                    knack_spell = spec.knack_spell,
                    low_mult = spec.low_mult,
                    low_base = spec.low_base,
                    high_mult = spec.high_mult,
                    high_base = spec.high_base,
                    drain_hook = spec.drain_hook,
                })
                if ok and spec.on_start then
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
    id = "mom:photokinesis.nether_effect_check_photokin_emp",
    kind = "action",
    params = { actor = "creature?", school = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        return psionics.run_drain_consequence(
            actor,
            p,
            (p and p.school) == "PHOTOKINETIC" and helpers.vitamin(actor, "vitamin_psionic_drain") >= 160,
            function(drain, diff)
                return helpers.clamp((drain - 195) * 2.5, 0, 87.5) + helpers.clamp((drain - 230) * 4, 0, 375) + psionics.nether_attune_difficulty_scaler(diff) + 20
            end,
            function()
                helpers.msg("There's a sudden burst of light and your hair stands on end!", "bad", actor)
                if actor then
                    services.characters.explosion(actor, { power = 10, emp_blast = true })
                end
            end,
            true
        )
    end,
})

hooks.define({
    id = "mom:photokinesis.photokinetic_sterilize_foods_prep",
    kind = "action",
    params = { actor = "creature?", target_item = "item?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local item = helpers.resolve_item(p)
        if item then
            helpers.set_var(
                actor,
                "photokinetic_sterilize_item_weight_in_grams",
                helpers.var_num(actor, "photokinetic_sterilize_item_weight_in_grams") + (helpers.creature_weight(item) / 1000)
            )
            helpers.set_item_flag(item, "PHOTOKIN_IRRADIATION_READY", true)
        end
        return true
    end,
})

hooks.define({
    id = "mom:photokinesis.photokin_radiation_sterilization_cost",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "effect_photokin_sterilization") then
            helpers.adjust_calories(actor, helpers.rand_int(0, 2) + 1, "-=", false)
            hooks.schedule(helpers.rand_int(10, 15), "mom:photokinesis.photokin_radiation_sterilization_cost", { actor = actor }, actor and { scope = "character", actor = actor } or nil)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:photokinesis.photokinetic_sterilize_foods",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.set_var(actor, "photokinetic_sterilize_item_weight_in_grams", 0)
        helpers.run_inv_items(actor, {
            mode = "manual_mult",
            title = "What food or drink do you want to sterilize?",
            criteria = { { category = "food" }, { category = "drink" } },
            on_item = function(item)
                hooks.call("mom:photokinesis.photokinetic_sterilize_foods_prep", {
                    actor = actor,
                    target_item = item,
                })
            end,
        })
        local wt = helpers.var_num(actor, "photokinetic_sterilize_item_weight_in_grams") / 40
        helpers.set_var(actor, "photokinetic_sterilize_item_weight_in_grams", wt)
        local turns = math.max(wt + 1, 1)
        helpers.add_effect(actor, "effect_photokin_sterilization", turns)
        helpers.assign_activity(actor, "ACT_PSI_PHOTOKIN_RADIATION_STERILIZATION", math.max(1, math.floor(turns)))
        hooks.call("mom:photokinesis.photokin_radiation_sterilization_cost", { actor = actor })
        return true
    end,
})

local CREATE_LIGHT_SPELLS = {
    [0] = "photokinetic_create_light_01",
    [8] = "photokinetic_create_light_02",
    [16] = "photokinetic_create_light_03",
}

hooks.define({
    id = "mom:photokinesis.photokin_create_light_switch",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local spell_id = CREATE_LIGHT_SPELLS[helpers.spell_level(actor, "photokinetic_create_light")]
        if spell_id then
            helpers.cast_spell(actor, spell_id, false, { targeted = true })
        end
        return true
    end,
})

hooks.define({
    id = "mom:photokinesis.photokin_invisibility_cancel_run",
    kind = "action",
    params = { actor = "creature?", movement_mode = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_trait(actor, "PHOTOKINETIC")
           and helpers.has_effect(actor, "effect_photokin_invisibility")
           and (p and p.movement_mode) == "run"
           and helpers.prob(math.max(80 - (helpers.spell_level(actor, "photokinetic_invisibility") * 3), 30), 1000) then
            helpers.msg("As you run, a shower of light outlines your path, revealing your position!", "bad", actor)
            helpers.remove_effect(actor, "effect_photokin_invisibility")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:photokinesis.photokin_invisibility_cancel_walk",
    kind = "action",
    params = { actor = "creature?", movement_mode = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local mode = (p and p.movement_mode) or ""
        if helpers.has_trait(actor, "PHOTOKINETIC")
           and helpers.has_effect(actor, "effect_photokin_invisibility")
           and (mode == "walk" or mode == "crouch" or mode == "prone")
           and helpers.prob(math.max(20 - helpers.spell_level(actor, "photokinetic_invisibility"), 4), 1000) then
            helpers.msg("As you move, light scatters around you in coruscating shards, revealing your position!", "bad", actor)
            helpers.remove_effect(actor, "effect_photokin_invisibility")
            return true
        end
        return false
    end,
})

local function clear_invisibility_melee(p)
    local actor = helpers.resolve_actor(p)
    if helpers.has_effect(actor, "effect_photokin_invisibility") then
        helpers.remove_effect(actor, "effect_photokin_invisibility")
        return true
    end
    return false
end

hooks.define({
    id = "mom:photokinesis.photokin_remove_invisibility_melee_character",
    kind = "action",
    params = { actor = "creature?" },
    run = clear_invisibility_melee,
})

hooks.define({
    id = "mom:photokinesis.photokin_remove_invisibility_melee_monster",
    kind = "action",
    params = { actor = "creature?" },
    run = clear_invisibility_melee,
})

hooks.define({
    id = "mom:photokinesis.photokin_dodge_cancel_attacked",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "effect_photokin_dodge") then
            hooks.call("mom:photokinesis.photokin_remove_light_dodge", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:photokinesis.photokin_light_army_drain",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return psionics.maintain_channeled_power(helpers.resolve_actor(p), {
            effect = "effect_photokin_light_army",
            spell = "photokinetic_light_army",
            difficulty = 9,
            low_mult = 4.5, low_base = 37.4, high_mult = 11, high_base = 96.5,
            drain_hook = "mom:photokinesis.photokin_light_army_drain",
        })
    end,
})

hooks.define({
    id = "mom:photokinesis.photokin_light_army_continuing_check",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.mons_nearby(actor, { "mon_photokin_army_image" }, 1000) >= 1 then
            hooks.schedule(1, "mom:photokinesis.photokin_light_army_continuing_check", { actor = actor }, actor and { scope = "character", actor = actor } or nil)
            return true
        end
        hooks.call("mom:psionic_maintenance.power_maintenance_minus_one", { actor = actor })
        hooks.call("mom:psionic_maintenance.power_maintenance_minus_one", { actor = actor })
        helpers.remove_effect(actor, "effect_photokin_light_army")
        return false
    end,
})

hooks.define({
    id = "mom:photokinesis.photokin_light_army_disappear_monsters",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p, false)
        if actor ~= nil then
            services.characters.die(actor, { remove_corpse = true, suppress_message = true })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:photokinesis.photokin_remove_light_army",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "effect_photokin_light_army") then
            hooks.call("mom:psionic_maintenance.power_maintenance_minus_one", { actor = actor })
            hooks.call("mom:psionic_maintenance.power_maintenance_minus_one", { actor = actor })
            helpers.remove_effect(actor, "effect_photokin_light_army")
            helpers.cast_spell(actor, "photokinetic_light_army_remove", false, {
                message = helpers.expand_text("The remaining light duplicates disappear.", actor),
            })
            return true
        end
        return false
    end,
})

local LIGHT_ARMY_BANDS = {
    { div = 1,   min_r = 1,  max_r = 8 },
    { div = 1.5, min_r = 8,  max_r = 25 },
    { div = 2.5, min_r = 25, max_r = 40 },
}

hooks.define({
    id = "mom:photokinesis.photokin_light_army_initiate",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "effect_photokin_light_army") then
            local cs = helpers.creature_snap(actor)
            local mg = helpers.safe_id("monster", "mon_photokin_army_image") or helpers.safe_id("monster_group", "mon_photokin_army_image")
            local lvl = helpers.spell_level(actor, "photokinetic_light_army")
            local mod = psionics.psionic_power_modifiers(actor)
            local lo = ((lvl * 0.75) + 2) * mod
            local hi = ((lvl * 1.5) + 5) * mod
            if cs and mg then
                for i = 1, #LIGHT_ARMY_BANDS do
                    local b = LIGHT_ARMY_BANDS[i]
                    services.spawns.population(mg, cs.position, {
                        count = math.floor(helpers.rand_float(lo / b.div, hi / b.div)),
                        min_radius = b.min_r,
                        max_radius = b.max_r,
                        lifespan = services.time.duration_from_turns(900),
                    })
                end
            end
            return psionics.start_channeled_power(actor, {
                effect = "effect_photokin_light_army",
                message = "A myriad of duplicates of yourself appear nearby!",
                add_before_maintenance = true,
                maintenance = 2,
                spell = "photokinetic_light_army",
                low_mult = 4.5, low_base = 37.4, high_mult = 11, high_base = 96.5,
                drain_hook = "mom:photokinesis.photokin_light_army_drain",
                on_start = function(a)
                    hooks.schedule(1, "mom:photokinesis.photokin_light_army_continuing_check", { actor = a }, a and { scope = "character", actor = a } or nil)
                end,
            })
        end
        hooks.call("mom:photokinesis.photokin_remove_light_army", { actor = actor })
        return false
    end,
})

hooks.define({
    id = "mom:photokinesis.photokin_light_up_enemy_target",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local caster = helpers.resolve_target(p) or actor
        local cs = helpers.char_snap(caster)
        local intel = (((cs and cs.stats and cs.stats.intelligence) or 0) + 10) / 20
        local lvl = helpers.spell_level(caster, "photokinetic_light_up_enemy")
        local scale = helpers.var_num(caster, "nether_attunement_power_scaling")
        helpers.set_var(actor, "photokinesis_intelligence", intel)
        helpers.set_var(actor, "photokinesis_power_level", lvl)
        helpers.set_var(actor, "nether_attunement_photokinesis_scaling", scale)
        helpers.add_effect(
            actor,
            "effect_photokin_enemy_light",
            helpers.rand_int(((lvl * 18) + 66) * intel * scale, ((lvl * 71) + 184) * intel * scale)
        )
        return true
    end,
})

hooks.define({
    id = "mom:photokinesis.photo_matrix_boost",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if (helpers.has_trait(actor, "PHOTOKINETIC") or helpers.has_trait(actor, "PSYCHIC_KNACK"))
           and helpers.wielded_has_flag(actor, "MATRIX_CRYSTAL_PHOTOKINESIS") then
            helpers.set_spell_adj(actor, "caster_level", "PHOTOKINETIC", "", "", 6, "=")
            helpers.set_spell_adj(actor, "caster_level", "", "photokinetic_camouflage_knack", "", 6, "=")
            helpers.set_spell_adj(actor, "caster_level", "", "photokinetic_hide_ugly_knack", "", 6, "=")
            helpers.set_spell_adj(actor, "caster_level", "", "photokinetic_radio_knack", "", 6, "=")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:photokinesis.powers_in_nether_check_photokinesis_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return psionics.check_nether_matrix_crystal(helpers.resolve_actor(p), "MATRIX_CRYSTAL_PHOTOKINESIS")
    end,
})

hooks.define({
    id = "mom:photokinesis.powers_in_nether_check_photokinesis",
    kind = "action",
    params = { actor = "creature?", school = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_trait(actor, "PHOTOKINETIC")
           and (p and p.school) == "PHOTOKINETIC"
           and (hooks.query("mom:nether_attunement.near_nether_related_location", { actor = actor })
                or hooks.query("mom:nether_attunement.you_are_in_nether_location", { actor = actor })) then
            hooks.call("mom:photokinesis.powers_in_nether_check_photokinesis_2", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:photokinesis.psionics_photokinetic_channeling_failure",
    kind = "action",
    params = { actor = "creature?", school = "string?", success = "bool?", difficulty = "number?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local drain = helpers.vitamin(actor, "vitamin_psionic_drain")
        local diff = (p and p.difficulty) or 0
        if helpers.has_trait(actor, "PHOTOKINETIC")
           and (p and p.school) == "PHOTOKINETIC"
           and ((drain >= 200 and not helpers.has_proficiency(actor, "prof_contemplation_photokinesis"))
                or (p and p.success == false)
                or hooks.query("mom:nether_attunement.caught_in_nether_weather", {}))
           and helpers.prob((10 * math.max(1, ((diff - 1) - (helpers.skill_level(actor, "metaphysics") / 2)) * 15)) + drain, 1000) then
            helpers.msg("Your powers rage out of control!", "bad", actor)
            hooks.call("mom:psionic_maintenance.end_psi_powers", { actor = actor })
            helpers.add_effect(actor, "psionic_overload", (30 * (1 + (drain / 2))) * helpers.rand_float(1, diff))
            helpers.add_effect(actor, "effect_photokin_myopia_overload", (15 * (1 + (drain / 2))) * helpers.rand_float(1, diff))
            helpers.add_effect(actor, "effect_photokin_lumination_overload", (15 * (1 + (drain / 2))) * helpers.rand_float(1, diff))
            return true
        end
        return false
    end,
})
