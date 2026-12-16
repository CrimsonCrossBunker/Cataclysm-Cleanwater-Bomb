-- Clairsentience psionic powers, astral projection, item examination, rad sense, and Nether checks.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.helpers")
local menus = require("logic.shared.menus")
local psionics = require("logic.shared.psionics")
local services = ccb.services

local ASTRAL_BANNED_ACTIVITIES = {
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

local CRAFT_BONUS_TRAITS = {
    [0] = "CLAIR_CRAFT_BONUS_01",
    [4] = "CLAIR_CRAFT_BONUS_02",
    [8] = "CLAIR_CRAFT_BONUS_03",
    [12] = "CLAIR_CRAFT_BONUS_04",
    [16] = "CLAIR_CRAFT_BONUS_05",
    [20] = "CLAIR_CRAFT_BONUS_06",
}

local NIGHT_EYES_EFFECTS = {
    "effect_clair_night_eyes_1", "effect_clair_night_eyes_2", "effect_clair_night_eyes_3",
    "effect_clair_night_eyes_4", "effect_clair_night_eyes_5", "effect_clair_night_eyes_6",
    "effect_clair_night_eyes_7", "effect_clair_night_eyes_8", "effect_clair_night_eyes",
}

local CRAFT_BONUS_LIST = {
    "CLAIR_CRAFT_BONUS_01", "CLAIR_CRAFT_BONUS_02", "CLAIR_CRAFT_BONUS_03",
    "CLAIR_CRAFT_BONUS_04", "CLAIR_CRAFT_BONUS_05", "CLAIR_CRAFT_BONUS_06",
}

hooks.define({
    id = "mom:clairsentience.clair_craft_bonus_switcher",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local trait = CRAFT_BONUS_TRAITS[helpers.spell_level(actor, "clair_craft_bonus")]
        if trait then
            helpers.grant_trait(actor, trait)
        end
        return true
    end,
})

local CHANNELED_POWERS = {
    {
        effect = "effect_clair_better_senses",
        spell = "clair_better_senses",
        knack_spell = "clair_better_senses_knack",
        difficulty = 1,
        low_mult = 215, low_base = 595, high_mult = 482, high_base = 1264,
        drain_hook = "mom:clairsentience.clair_better_senses_drain",
        remove_hook = "mom:clairsentience.clair_remove_better_senses",
        init_hook = "mom:clairsentience.clair_better_senses_initiate",
        start_msg = "All of your senses are enhanced.",
        message_after_maintenance = true,
        remove_msg = "The world now seems separated from you by a thin veil.",
    },
    {
        effect = "effect_clair_clear_sight",
        spell = "clair_clear_sight",
        difficulty = 8,
        low_mult = 12, low_base = 150, high_mult = 25, high_base = 450,
        drain_hook = "mom:clairsentience.clair_clear_sight_drain",
        remove_hook = "mom:clairsentience.clair_remove_clear_sight",
        init_hook = "mom:clairsentience.clair_clear_sight_initiate",
        start_msg = "Your senses sharpen and all distractions vanish.",
    },
    {
        effect = "effect_clair_craft_bonus",
        spell = "clair_craft_bonus",
        difficulty = 6,
        low_mult = 250, low_base = 1215, high_mult = 600, high_base = 2700,
        drain_hook = "mom:clairsentience.clair_craft_bonus_drain",
        remove_hook = "mom:clairsentience.clair_remove_craft_bonus",
        init_hook = "mom:clairsentience.clair_craft_bonus_initiate",
        start_msg = "You can see how it all fits together, and how it *should* fit together.",
        remove_effects = { "effect_clair_craft_bonus", "effect_clair_craft_bonus_blindness" },
        lose_traits = CRAFT_BONUS_LIST,
        on_start = function(a)
            hooks.call("mom:clairsentience.clair_craft_bonus_switcher", { actor = a })
        end,
    },
    {
        effect = "effect_clair_premonition",
        spell = "clair_danger_sense",
        knack_spell = "clair_danger_sense_knack",
        difficulty = 2,
        low_mult = 303, low_base = 1174, high_mult = 1002, high_base = 2232,
        drain_hook = "mom:clairsentience.clair_danger_sense_drain",
        remove_hook = "mom:clairsentience.clair_remove_danger_sense",
        init_hook = "mom:clairsentience.clair_danger_sense_initiate",
        start_msg = "You become preternaturally aware of possible dangers.",
    },
    {
        effect = "effect_clair_dodge",
        spell = "clair_dodge_power",
        difficulty = 6,
        low_mult = 9, low_base = 120, high_mult = 17, high_base = 450,
        drain_hook = "mom:clairsentience.clair_dodge_power_drain",
        remove_hook = "mom:clairsentience.clair_remove_dodge_power",
        init_hook = "mom:clairsentience.clair_dodge_power_initiate",
        start_msg = "You can see a premonition of your enemies' attacks like a ghostly image.",
    },
    {
        effect = "effect_clair_group_tactics_self",
        spell = "clair_group_tactics",
        difficulty = 9,
        low_mult = 9, low_base = 60, high_mult = 23, high_base = 180,
        drain_hook = "mom:clairsentience.clair_group_tactics_drain",
        remove_hook = "mom:clairsentience.clair_remove_group_tactics",
        init_hook = "mom:clairsentience.clair_group_tactics_initiate",
        start_msg = "As the visions overtake you, you start involuntarily calling out warnings to your allies.",
        maintenance = 2,
    },
    {
        effect = "effect_clair_night_eyes",
        spell = "clair_night_vision",
        difficulty = 1,
        low_mult = 150, low_base = 290, high_mult = 270, high_base = 980,
        drain_hook = "mom:clairsentience.clair_night_eyes_drain",
        remove_hook = "mom:clairsentience.clair_remove_night_eyes",
        init_hook = "mom:clairsentience.clair_night_eyes_initiate",
        start_msg = "You open your senses to the world.",
        remove_before_maintenance = true,
        remove_effects = NIGHT_EYES_EFFECTS,
    },
    {
        effect = "effect_clair_ranged_enhance",
        spell = "clair_ranged_enhance",
        difficulty = 4,
        low_mult = 8, low_base = 210, high_mult = 25, high_base = 640,
        drain_hook = "mom:clairsentience.clair_ranged_enhance_drain",
        remove_hook = "mom:clairsentience.clair_remove_ranged_enhance",
        init_hook = "mom:clairsentience.clair_ranged_enhance_initiate",
        start_msg = "Distances seem to narrow and your enemies' movements seem to slow as their vulnerabilities are laid bare.",
    },
    {
        effect = "effect_clair_see_auras",
        spell = "clair_see_auras",
        difficulty = 3,
        low_mult = 90, low_base = 650, high_mult = 190, high_base = 1130,
        drain_hook = "mom:clairsentience.clair_see_auras_drain",
        remove_hook = "mom:clairsentience.clair_remove_see_auras",
        init_hook = "mom:clairsentience.clair_see_auras_initiate",
        start_msg = "Swirling colors coalesce around others' bodies",
    },
    {
        effect = "effect_clair_sense_hostile_creatures",
        spell = "clair_sense_hostile_creatures",
        difficulty = 5,
        low_mult = 45, low_base = 120, high_mult = 75, high_base = 490,
        drain_hook = "mom:clairsentience.clair_sense_hostile_creatures_drain",
        remove_hook = "mom:clairsentience.clair_remove_sense_hostile_creatures",
        init_hook = "mom:clairsentience.clair_sense_hostile_creatures_initiate",
        start_msg = "You open your senses to the dangers of the world.",
    },
    {
        effect = "effect_clair_speed_reader",
        spell = "clair_speed_reading",
        difficulty = 2,
        low_mult = 372, low_base = 720, high_mult = 810, high_base = 1400,
        start_low_base = 7200,
        drain_hook = "mom:clairsentience.clair_speed_reading_drain",
        remove_hook = "mom:clairsentience.clair_remove_speed_read",
        init_hook = "mom:clairsentience.clair_speed_reading_initiate",
        start_msg = "You feel like sitting down with a good book.",
        message_after_maintenance = true,
        remove_msg = "Your eyes ache a bit.  Maybe it's time to put the book down.",
    },
}

for i = 1, #CHANNELED_POWERS do
    local spec = CHANNELED_POWERS[i]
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
                message = spec.remove_msg,
                maintenance = spec.maintenance,
                remove_before_maintenance = spec.remove_before_maintenance,
                remove_effects = spec.remove_effects,
                lose_traits = spec.lose_traits,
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
                    message_after_maintenance = spec.message_after_maintenance,
                    maintenance = spec.maintenance,
                    spell = spec.spell,
                    knack_spell = spec.knack_spell,
                    low_mult = spec.low_mult,
                    low_base = spec.start_low_base or spec.low_base,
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
    id = "mom:clairsentience.clair_astral_projection_cant_do_that",
    kind = "action",
    params = { actor = "creature?", activity = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "effect_clair_astral_projection")
           and ASTRAL_BANNED_ACTIVITIES[(p and p.activity) or ""] then
            if actor then
                services.activities.cancel(actor)
            end
            helpers.msg("You can't perform that activity while astrally projecting.", "bad", actor)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:clairsentience.clair_astral_projection_deactivate_remove_body",
    kind = "action",
    params = { actor = "creature?", target_item = "item?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local item = helpers.resolve_item(p)
        local pos = helpers.creature_pos(actor)
        if pos and item then
            services.world.remove_item(pos, item)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:clairsentience.clair_astral_projection_deactivate",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.remove_item(actor, "item_clair_astral_projection_cord")
        helpers.remove_effect(actor, "effect_clair_astral_projection")
        helpers.remove_effect(actor, "incorporeal")
        helpers.lose_trait(actor, "CLAIR_ASTRAL_PROJECTION_APPEARANCE")
        local sg = helpers.safe_id("spell", "clair_astral_projection_return")
        if actor and sg then
            services.spells.set_level(actor, sg, -1)
        end
        helpers.teleport(actor, helpers.get_tripoint(actor, "clair_astral_projection_original_location"))
        helpers.run_map_items(actor, {
            mode = "all",
            min_r = 0,
            max_r = 0,
            criteria = { { id = "body_astral_projection" } },
            on_item = function(item)
                hooks.call("mom:clairsentience.clair_astral_projection_deactivate_remove_body", {
                    actor = actor,
                    target_item = item,
                })
            end,
        })
        return true
    end,
})

hooks.define({
    id = "mom:clairsentience.clair_astral_projection_initiate_post_vehicle_check",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local loc = helpers.find_location(actor, { wopts = { min_radius = 0, max_radius = 0 } })
        if loc then
            helpers.set_var(actor, "clair_astral_projection_original_location", loc)
        end
        helpers.add_effect(actor, "effect_clair_astral_projection", -1)
        helpers.add_effect(actor, "incorporeal", -1)
        helpers.msg("As you meditate, you feel your spirit slipping free from your body.", "good", actor)
        helpers.grant_trait(actor, "CLAIR_ASTRAL_PROJECTION_APPEARANCE")
        helpers.spawn_item(actor, "body_astral_projection", 1, false, false)
        helpers.spawn_item(actor, "item_clair_astral_projection_cord", 1, false, true)
        local sg = helpers.safe_id("spell", "clair_astral_projection_return")
        if actor and sg then
            services.spells.set_level(actor, sg, 0)
        end
        return true
    end,
})

hooks.define({
    id = "mom:clairsentience.clair_astral_projection_initiate",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local cs = helpers.char_snap(actor)
        if not (cs and cs.movement and cs.movement.controlling_vehicle == true) then
            hooks.call("mom:clairsentience.clair_astral_projection_initiate_post_vehicle_check", { actor = actor })
            return true
        end
        helpers.add_effect(actor, "effect_no_nether_attunement_from_channel", 0)
        helpers.msg("Trying to send your spirit out of your body while driving is dangerous at best and suicidal at worst.  You had better not do it.", "mixed", actor)
        return false
    end,
})

hooks.define({
    id = "mom:clairsentience.clair_astral_projection_movement_stamina",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "effect_clair_astral_projection") then
            local cost = math.max(75 - (helpers.spell_level(actor, "clair_astral_projection") * 3), 25)
            helpers.set_char_val_extra(actor, "stamina", cost, "-=")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:clairsentience.clair_astral_projection_no_stamina_return",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local cs = helpers.char_snap(actor)
        local stam = (cs and cs.needs and cs.needs.stamina) or 0
        if helpers.has_effect(actor, "effect_clair_astral_projection")
           and (helpers.has_effect(actor, "winded") or stam == 0) then
            hooks.call("mom:clairsentience.clair_astral_projection_deactivate", { actor = actor })
            return true
        end
        return false
    end,
})

local function crafting_blind_ok(actor, activity)
    return helpers.has_effect(actor, "effect_clair_craft_bonus")
        and (activity == "ACT_MULTIPLE_CRAFT" or activity == "ACT_CRAFT")
end

hooks.define({
    id = "mom:clairsentience.clair_crafting_add_blindness_when_crafting",
    kind = "action",
    params = { actor = "creature?", activity = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if crafting_blind_ok(actor, (p and p.activity) or "") then
            helpers.add_effect(actor, "effect_clair_craft_bonus_blindness", 43200)
            helpers.msg("You close your eyes as the visions overtake you.", "mixed", actor)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:clairsentience.clair_crafting_remove_blindness_when_done_crafting",
    kind = "action",
    params = { actor = "creature?", activity = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if crafting_blind_ok(actor, (p and p.activity) or "")
           and helpers.has_effect(actor, "effect_clair_craft_bonus_blindness") then
            helpers.remove_effect(actor, "effect_clair_craft_bonus_blindness")
            helpers.msg("You open your eyes as the visions fade.", "neutral", actor)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:clairsentience.clair_discern_weakness",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local caster = helpers.resolve_target(p) or actor
        local cs = helpers.char_snap(caster)
        local intel = (((cs and cs.stats and cs.stats.intelligence) or 0) + 10) / 20
        local lvl = helpers.spell_level(caster, "clair_spot_weakness")
        local scale = helpers.var_num(caster, "nether_attunement_power_scaling")
        helpers.set_var(actor, "discern_weakness_clear_intelligence", intel)
        helpers.set_var(actor, "discern_weakness_clear_power_level", lvl)
        helpers.set_var(actor, "nether_attunement_discern_weakness_scaling", scale)
        local dur = helpers.rand_float(((lvl * 1.5) + 13.5) * intel * scale, ((lvl * 2.5) + 30) * intel * scale)
        helpers.add_effect(actor, "effect_clair_weak_point", dur)
        return true
    end,
})

hooks.define({
    id = "mom:clairsentience.clair_examine_item_detection",
    kind = "action",
    params = { actor = "creature?", target_item = "item?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local item = helpers.resolve_item(p)
        local mod = math.min(helpers.spell_level(actor, "clair_examine_item") + helpers.spell_level(actor, "clair_examine_item_knack"), 10)
        mod = (10 - mod) / 50
        local snap = item and item.kind == "character" and helpers.char_snap(item) or nil
        local base_res = (snap and snap.combat and snap.combat.artifact_resonance) or 0
        local res = base_res * helpers.rand_float(1 - mod, 1 + mod)
        if res > 0 then
            helpers.msg(
                "The strange object has an otherworldly resonance about it (about <color_light_cyan><context_val:artifact_resonance></color> resonance ).",
                "neutral",
                actor,
                nil,
                { artifact_resonance = res }
            )
        end
        if item and helpers.item_has_flag(item, "FIFTH_SUN_TECHNOLOGY") then
            helpers.msg(
                "You have a sense of vast distances from this object, as though it came from a place you would never find on any map.  For a moment, you see an eagle stooping over a snake, wings flashing in the sun, and a vast shape moving through the void between the stars.",
                "neutral",
                actor
            )
        end
        return true
    end,
})

hooks.define({
    id = "mom:clairsentience.clair_examine_item_initiate",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.run_inv_items(actor, {
            mode = "manual",
            on_item = function(item)
                hooks.call("mom:clairsentience.clair_examine_item_detection", {
                    actor = actor,
                    target_item = item,
                })
            end,
        })
        return true
    end,
})

hooks.define({
    id = "mom:clairsentience.clair_matrix_boost",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if (helpers.has_trait(actor, "CLAIRSENTIENT") or helpers.has_trait(actor, "PSYCHIC_KNACK"))
           and helpers.wielded_has_flag(actor, "MATRIX_CRYSTAL_CLAIRSENTIENCE") then
            helpers.set_spell_adj(actor, "caster_level", "CLAIRSENTIENT", "", "", 6, "=")
            helpers.set_spell_adj(actor, "caster_level", "", "clair_better_senses_knack", "", 6, "=")
            helpers.set_spell_adj(actor, "caster_level", "", "clair_danger_sense_knack", "", 6, "=")
            helpers.set_spell_adj(actor, "caster_level", "", "clair_examine_item_knack", "", 6, "=")
            helpers.set_spell_adj(actor, "caster_level", "", "clair_astral_projection_knack", "", 6, "=")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:clairsentience.clair_rad_sense_outside.can",
    kind = "query",
    params = {},
    run = function(_) return true end,
})

hooks.define({
    id = "mom:clairsentience.clair_rad_sense_outside",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.cast_spell(actor, "clair_sense_rads_outside", false, nil)
        helpers.cast_spell(actor, "clair_sense_rads_outside_spawn_item", false, nil)
        return true
    end,
})

hooks.define({
    id = "mom:clairsentience.clair_rad_sense_outside_recurring",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_trait(actor, "CLAIRSENTIENT") then
            if actor then
                services.variables.set(actor, "eoc_deact:EOC_CLAIR_RAD_SENSE_OUTSIDE_RECURRING", 1)
            end
            return false
        end
        if helpers.has_effect(actor, "effect_clair_sense_rads_self") then
            helpers.remove_item(actor, "clair_sense_rad_item")
            helpers.cast_spell(actor, "clair_sense_rads_outside_spawn_item", false, nil)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:clairsentience.clair_rad_sense_self.can",
    kind = "query",
    params = {},
    run = function(_) return true end,
})

hooks.define({
    id = "mom:clairsentience.clair_rad_sense_self",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        helpers.cast_spell(helpers.resolve_actor(p), "clair_sense_rads_self", false, nil)
        return true
    end,
})

hooks.define({
    id = "mom:clairsentience.clair_rad_sense",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        menus.choose(actor, {
            title = "Select an option",
            allow_cancel = false,
            choices = {
                { id = "1", label = "Check yourself",          description = "Cast your subtle senses over yourself, seeing if you are contaminated with radiation.", hotkey = "1", show_disabled = true, run = "mom:clairsentience.clair_rad_sense_self" },
                { id = "2", label = "Check your surroundings", description = "Open your inner eye, searching your environment for dangerous radiation.",               hotkey = "2", show_disabled = true, run = "mom:clairsentience.clair_rad_sense_outside" },
                { id = "3", label = "Nevermind",               description = "Do nothing for now.",                                                                  hotkey = "3", show_disabled = true, run = "mom:pyrokinesis.no_effect" },
            },
        }, p)
        return true
    end,
})

local function actor_radiation(actor)
    return helpers.char_need(actor, "radiation")
end

hooks.define({
    id = "mom:clairsentience.clair_rad_sense_self_report_6",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if actor_radiation(actor) >= 501 then
            helpers.notice("Turning your senses on yourself, you see a steady glow all along your muscles and bones.  You are in real trouble if you don't deal with your radiation immediately.", actor)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:clairsentience.clair_rad_sense_self_report_5",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local rad = actor_radiation(actor)
        if rad >= 201 and rad <= 500 then
            helpers.notice("Turning your senses on yourself, you see a glow along your bones.  You had best seek treatment, and soon.", actor)
            return true
        end
        hooks.call("mom:clairsentience.clair_rad_sense_self_report_6", { actor = actor })
        return false
    end,
})

hooks.define({
    id = "mom:clairsentience.clair_rad_sense_self_report_4",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local rad = actor_radiation(actor)
        if rad >= 101 and rad <= 200 then
            helpers.msg("Turning your senses on yourself, you see a faint glow spreading outward from your core to your limbs.  You're getting closer to dangerous levels--you should deal with it before it gets worse.", "bad", actor)
            return true
        end
        hooks.call("mom:clairsentience.clair_rad_sense_self_report_5", { actor = actor })
        return false
    end,
})

hooks.define({
    id = "mom:clairsentience.clair_rad_sense_self_report_3",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local rad = actor_radiation(actor)
        if rad >= 51 and rad <= 100 then
            helpers.msg("Turning your senses on yourself, you see a dull glow along your core.  Your radiation is climbing, though it's still not in the danger zone.", "bad", actor)
            return true
        end
        hooks.call("mom:clairsentience.clair_rad_sense_self_report_4", { actor = actor })
        return false
    end,
})

hooks.define({
    id = "mom:clairsentience.clair_rad_sense_self_report_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local rad = actor_radiation(actor)
        if rad > 0 and rad <= 50 then
            helpers.msg("Turning your senses on yourself, you see a few dull glimmers, hidden deep in your flesh.  The damage is minimal for now, but you had best not let it fester.", "mixed", actor)
            return true
        end
        hooks.call("mom:clairsentience.clair_rad_sense_self_report_3", { actor = actor })
        return false
    end,
})

hooks.define({
    id = "mom:clairsentience.clair_rad_sense_self_report",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if actor_radiation(actor) <= 0 then
            helpers.msg("Turning your senses on yourself, you see none of the insidious glow typical of radiation.  You are in the clear, for now.", "good", actor)
            return true
        end
        hooks.call("mom:clairsentience.clair_rad_sense_self_report_2", { actor = actor })
        return false
    end,
})

hooks.define({
    id = "mom:clairsentience.nether_effect_check_clair_blurred_sight",
    kind = "action",
    params = { actor = "creature?", school = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        return psionics.run_drain_consequence(
            actor,
            p,
            (p and p.school) == "CLAIRSENTIENT" and helpers.vitamin(actor, "vitamin_psionic_drain") >= 55,
            function(drain, diff)
                return helpers.clamp((drain - 95) * 1.5, 0, 90) + helpers.clamp((drain - 155) * 2.5, 0, 300) + psionics.nether_attune_difficulty_scaler(diff) + 30
            end,
            function(drain)
                helpers.msg("As you unleash your powers, your vision blurs!", "bad", actor)
                helpers.add_effect(actor, "effect_nether_attunement_clair_blurred_sight", 1200 * helpers.rand_float(drain / 2, drain * 2))
            end,
            true
        )
    end,
})

hooks.define({
    id = "mom:clairsentience.powers_in_nether_check_clairsentience_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return psionics.check_nether_matrix_crystal(helpers.resolve_actor(p), "MATRIX_CRYSTAL_CLAIRSENTIENCE")
    end,
})

hooks.define({
    id = "mom:clairsentience.powers_in_nether_check_clairsentience",
    kind = "action",
    params = { actor = "creature?", school = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_trait(actor, "CLAIRSENTIENT")
           and (p and p.school) == "CLAIRSENTIENT"
           and (hooks.query("mom:nether_attunement.near_nether_related_location", { actor = actor })
                or hooks.query("mom:nether_attunement.you_are_in_nether_location", { actor = actor })) then
            hooks.call("mom:clairsentience.powers_in_nether_check_clairsentience_2", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:clairsentience.psionics_clairsentient_channeling_failure",
    kind = "action",
    params = { actor = "creature?", school = "string?", success = "bool?", difficulty = "number?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local drain = helpers.vitamin(actor, "vitamin_psionic_drain")
        local diff = (p and p.difficulty) or 0
        if helpers.has_trait(actor, "CLAIRSENTIENT")
           and (p and p.school) == "CLAIRSENTIENT"
           and ((drain >= 200 and not helpers.has_proficiency(actor, "prof_contemplation_clairsentience"))
                or (p and p.success == false)
                or hooks.query("mom:nether_attunement.caught_in_nether_weather", {}))
           and helpers.prob((10 * math.max(1, ((diff - 1) - (helpers.skill_level(actor, "metaphysics") / 2)) * 15)) + drain, 1000) then
            helpers.msg("Your powers rage out of control!", "bad", actor)
            hooks.call("mom:psionic_maintenance.end_psi_powers", { actor = actor })
            helpers.add_effect(actor, "psionic_overload", (30 * (1 + (drain / 2))) * helpers.rand_float(1, diff))
            helpers.add_effect(actor, "blind_clair_overload", (2 * (1 + (drain / 2))) * helpers.rand_float(1, diff))
            helpers.add_effect(actor, "deaf_clair_overload", (2 * (1 + (drain / 2))) * helpers.rand_float(1, diff))
            return true
        end
        return false
    end,
})
