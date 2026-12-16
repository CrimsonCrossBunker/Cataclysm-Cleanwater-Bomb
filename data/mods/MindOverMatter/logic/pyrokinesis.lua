-- Pyrokinesis psionic powers, maintained channels, cauterize, thermogenesis, and Nether checks.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.helpers")
local menus = require("logic.shared.menus")
local psionics = require("logic.shared.psionics")
local services = ccb.services

local FIRE_TOOL_ITEMS = {
    "pyrokinetic_fire_tool",
    "pyrokinetic_fire_tool_four_arms",
    "pyrokinetic_fire_tool_six_arms",
    "pyrokinetic_fire_tool_eight_arms",
}

hooks.define({
    id = "mom:pyrokinesis.no_effect.can",
    kind = "query",
    params = {},
    run = function(_)
        return true
    end,
})

hooks.define({
    id = "mom:pyrokinesis.no_effect",
    kind = "action",
    params = {},
    run = function(_)
        return true
    end,
})

hooks.define({
    id = "mom:pyrokinesis.pyrokin_call_flame_grant_item_3",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_trait(actor, "ARM_TENTACLES_4") then
            helpers.spawn_item(actor, "pyrokinetic_fire_tool_four_arms", 1, false, true)
            return true
        end
        helpers.spawn_item(actor, "pyrokinetic_fire_tool", 1, false, true)
        return false
    end,
})

hooks.define({
    id = "mom:pyrokinesis.pyrokin_call_flame_grant_item_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_trait(actor, "ARACHNID_ARMS_OK") then
            helpers.spawn_item(actor, "pyrokinetic_fire_tool_six_arms", 1, false, true)
            return true
        end
        hooks.call("mom:pyrokinesis.pyrokin_call_flame_grant_item_3", { actor = actor })
        return false
    end,
})

hooks.define({
    id = "mom:pyrokinesis.pyrokin_call_flame_grant_item",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_trait(actor, "ARM_TENTACLES_8") then
            helpers.spawn_item(actor, "pyrokinetic_fire_tool_eight_arms", 1, false, true)
            return true
        end
        hooks.call("mom:pyrokinesis.pyrokin_call_flame_grant_item_2", { actor = actor })
        return false
    end,
})

local CHANNELED_POWERS = {
    {
        effect = "effect_pyrokinetic_aura",
        spell = "pyrokinetic_aura",
        knack_spell = "pyrokinetic_aura_knack",
        low_mult = 7, low_base = 45, high_mult = 19, high_base = 180,
        drain_hook = "mom:pyrokinesis.pyrokin_blazing_aura_drain",
        remove_hook = "mom:pyrokinesis.pyrokin_remove_blazing_aura",
        init_hook = "mom:pyrokinesis.pyrokin_blazing_aura_initiate",
        start_msg = "You set the air around yourself ablaze.",
    },
    {
        effect = "effect_pyrokinetic_fire_tool",
        spell = "pyrokinetic_call_flames",
        knack_spell = "pyrokinetic_call_flames_knack",
        low_mult = 50, low_base = 500, high_mult = 160, high_base = 1800,
        drain_hook = "mom:pyrokinesis.pyrokin_call_flame_drain",
        remove_hook = "mom:pyrokinesis.pyro_remove_fire_tool",
        init_hook = "mom:pyrokinesis.pyrokin_call_flame_initiate",
        start_msg = "Flames begin dancing in the air above your hand.",
        add_before_maintenance = true,
        remove_msg = "The flames over your hand gutter and die out.",
        remove_msg_type = "bad",
        remove_items = FIRE_TOOL_ITEMS,
        on_start = function(a)
            hooks.call("mom:pyrokinesis.pyrokin_call_flame_grant_item", { actor = a })
        end,
    },
    {
        effect = "effect_pyrokinetic_flame_immunity",
        spell = "pyrokinetic_flame_immunity",
        difficulty = 7,
        low_mult = 11, low_base = 90, high_mult = 47, high_base = 570,
        drain_hook = "mom:pyrokinesis.pyrokin_flame_immunity_drain",
        remove_hook = "mom:pyrokinesis.pyrokin_remove_flame_immunity",
        init_hook = "mom:pyrokinesis.pyrokin_flame_immunity_initiate",
        start_msg = "The nearby air loses any heat.",
    },
    {
        effect = "effect_pyrokinetic_torch_weld",
        has_item = "pyrokinetic_torch_weld",
        spell = "pyrokinetic_lance",
        difficulty = 5,
        low_mult = 114, low_base = 205, high_mult = 492, high_base = 2460,
        drain_hook = "mom:pyrokinesis.pyrokin_torch_weld_drain",
        remove_hook = "mom:pyrokinesis.pyro_remove_torch_weld",
        init_hook = "mom:pyrokinesis.pyrokin_torch_weld_initiate",
        start_msg = "A searing line of flame springs forth from your finger.",
        spawn_item = "pyrokinetic_torch_weld",
        remove_msg = "The line of fire vanishes in an instant.",
        remove_msg_type = "bad",
        remove_items = { "pyrokinetic_torch_weld" },
    },
    {
        effect = "effect_pyrokinetic_cloak",
        spell = "pyrokinetic_cloak",
        knack_spell = "pyrokinetic_cloak_knack",
        low_mult = 29, low_base = 180, high_mult = 192, high_base = 1440,
        drain_hook = "mom:pyrokinesis.pyrokin_warmth_cloak_drain",
        remove_hook = "mom:pyrokinesis.pyro_remove_warmth_cloak",
        init_hook = "mom:pyrokinesis.pyrokin_warmth_cloak_initiate",
        start_msg = "You heat the nearby air to a comfortable temperature.",
    },
}

for i = 1, #CHANNELED_POWERS do
    local spec = CHANNELED_POWERS[i]
    hooks.define({
        id = spec.drain_hook,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            return psionics.maintain_channeled_power(helpers.resolve_actor(p), {
                effect = spec.has_item and nil or spec.effect,
                has_item = spec.has_item,
                spell = spec.spell,
                knack_spell = spec.knack_spell,
                difficulty = spec.difficulty,
                low_mult = spec.low_mult,
                low_base = spec.low_base,
                high_mult = spec.high_mult,
                high_base = spec.high_base,
                drain_hook = spec.drain_hook,
            })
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
                message_type = spec.remove_msg_type,
                remove_items = spec.remove_items,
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

local CAUTERIZE_PARTS = {
    {
        bp = "head", label_bp = "head", fail_pain_lo = 2, fail_pain_hi = 6, ok_pain_lo = 1, ok_pain_hi = 4,
        caut_hook = "mom:pyrokinesis.pyrokin_cauterize_head",
        caut2_hook = "mom:pyrokinesis.pyrokin_cauterize_head_2",
        inf_hook = "mom:pyrokinesis.pyrokin_cauterize_head_infection_check",
        inf2_hook = "mom:pyrokinesis.pyrokin_cauterize_head_infection_check_check_2",
    },
    {
        bp = "arm_l", label_bp = "left arm", fail_pain_lo = 1, fail_pain_hi = 3, ok_pain_lo = 1, ok_pain_hi = 2,
        caut_hook = "mom:pyrokinesis.pyrokin_cauterize_left_arm",
        caut2_hook = "mom:pyrokinesis.pyrokin_cauterize_left_arm_2",
        inf_hook = "mom:pyrokinesis.pyrokin_cauterize_left_arm_infection_check",
        inf2_hook = "mom:pyrokinesis.pyrokin_cauterize_left_arm_infection_check_2",
    },
    {
        bp = "leg_l", label_bp = "left leg", fail_pain_lo = 1, fail_pain_hi = 3, ok_pain_lo = 1, ok_pain_hi = 2,
        caut_hook = "mom:pyrokinesis.pyrokin_cauterize_left_leg",
        caut2_hook = "mom:pyrokinesis.pyrokin_cauterize_left_leg_2",
        inf_hook = "mom:pyrokinesis.pyrokin_cauterize_left_leg_infection_check",
        inf2_hook = "mom:pyrokinesis.pyrokin_cauterize_left_leg_infection_check_2",
    },
    {
        bp = "arm_r", label_bp = "right arm", fail_pain_lo = 1, fail_pain_hi = 3, ok_pain_lo = 1, ok_pain_hi = 2,
        caut_hook = "mom:pyrokinesis.pyrokin_cauterize_right_arm",
        caut2_hook = "mom:pyrokinesis.pyrokin_cauterize_right_arm_2",
        inf_hook = "mom:pyrokinesis.pyrokin_cauterize_right_arm_infection_check",
        inf2_hook = "mom:pyrokinesis.pyrokin_cauterize_right_arm_infection_check_2",
    },
    {
        bp = "leg_r", label_bp = "right leg", fail_pain_lo = 1, fail_pain_hi = 3, ok_pain_lo = 1, ok_pain_hi = 2,
        caut_hook = "mom:pyrokinesis.pyrokin_cauterize_right_leg",
        caut2_hook = "mom:pyrokinesis.pyrokin_cauterize_right_leg_2",
        inf_hook = "mom:pyrokinesis.pyrokin_cauterize_right_leg_infection_check",
        inf2_hook = "mom:pyrokinesis.pyrokin_cauterize_right_leg_infection_check_2",
    },
    {
        bp = "torso", label_bp = "torso", fail_pain_lo = 1, fail_pain_hi = 3, ok_pain_lo = 1, ok_pain_hi = 3,
        caut_hook = "mom:pyrokinesis.pyrokin_cauterize_body",
        caut2_hook = "mom:pyrokinesis.pyrokin_cauterize_body_2",
        inf_hook = "mom:pyrokinesis.pyrokin_cauterize_torso_infection_check",
        inf2_hook = "mom:pyrokinesis.pyrokin_cauterize_torso_infection_check_2",
    },
}

for i = 1, #CAUTERIZE_PARTS do
    local part = CAUTERIZE_PARTS[i]
    hooks.define({
        id = part.inf2_hook,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = helpers.resolve_actor(p)
            local inten = helpers.effect_intensity(actor, "infected", part.bp)
            if inten >= 1 then
                helpers.add_effect(actor, "infected", -1, part.bp, inten + 1)
                helpers.msg("The infection on your " .. part.label_bp .. " is getting worse.", "bad", actor)
                return true
            end
            helpers.add_effect(actor, "infected", -1, part.bp, 1)
            helpers.msg("The wound on your " .. part.label_bp .. " you tried to cauterize is starting to itch and swell.  It's probably infected.", "bad", actor)
            return false
        end,
    })

    hooks.define({
        id = part.inf_hook,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = helpers.resolve_actor(p)
            if helpers.prob(1, 15) then
                hooks.call(part.inf2_hook, { actor = actor })
                return true
            end
            return false
        end,
    })

    hooks.define({
        id = part.caut2_hook,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = helpers.resolve_actor(p)
            local ok = helpers.has_trait(actor, "PROF_MED")
                or helpers.has_proficiency(actor, "prof_burn_care")
                or ((helpers.rand_int(1, 10) + helpers.skill_level(actor, "firstaid")) > 7)
            local dur = helpers.rand_int(0, 10800) + 3600
            local post_inten = helpers.effect_intensity(actor, "effect_psi_post_cauterize", part.bp) + 1
            helpers.add_effect(actor, "effect_psi_post_cauterize", dur, part.bp, post_inten)
            if ok then
                helpers.msg("There is a moment of searing pain, and when you look at the wound, The bleeding has stopped.", "good", actor)
                helpers.remove_effect(actor, "bleed", part.bp)
                helpers.set_char_hp(actor, part.bp, 1, "-=")
                if actor then
                    services.characters.adjust(actor, { pain = math.floor(helpers.rand_float(part.ok_pain_lo, part.ok_pain_hi)) })
                end
            else
                helpers.msg("There is a moment of searing pain, but when you look at the wound, you're still bleeding.  You'll have to try again.", "bad", actor)
                helpers.set_char_hp(actor, part.bp, 3, "-=")
                if actor then
                    services.characters.adjust(actor, { pain = math.floor(helpers.rand_float(part.fail_pain_lo, part.fail_pain_hi)) })
                end
            end
            hooks.schedule(helpers.rand_int(21600, 86400), part.inf_hook, { actor = actor }, actor and { scope = "character", actor = actor } or nil)
            return ok
        end,
    })

    hooks.define({
        id = part.caut_hook .. ".can",
        kind = "query",
        params = { actor = "creature?" },
        run = function(p)
            return helpers.effect_intensity(helpers.resolve_actor(p), "bleed", part.bp) <= 29
        end,
    })

    hooks.define({
        id = part.caut_hook,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = helpers.resolve_actor(p)
            if helpers.effect_intensity(actor, "bleed", part.bp) <= 29 then
                hooks.call(part.caut2_hook, { actor = actor })
                return true
            end
            helpers.msg("The bleeding is too much for you to stop with your powers.", "bad", actor)
            return false
        end,
    })
end

hooks.define({
    id = "mom:pyrokinesis.pyrokin_cauterize_selector",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        menus.choose(actor, {
            title = "Select an option",
            allow_cancel = false,
            choices = {
                { id = "1", label = "Left Arm",   description = "Cauterize wounds on the left arm.",  hotkey = "1", show_disabled = true, run = "mom:pyrokinesis.pyrokin_cauterize_left_arm" },
                { id = "2", label = "Right Arm",  description = "Cauterize wounds on the right arm.", hotkey = "2", show_disabled = true, run = "mom:pyrokinesis.pyrokin_cauterize_right_arm" },
                { id = "3", label = "Head",       description = "Cauterize wounds on the head.",      hotkey = "3", show_disabled = true, run = "mom:pyrokinesis.pyrokin_cauterize_head" },
                { id = "4", label = "Left Leg",   description = "Cauterize wounds on the left leg.",  hotkey = "4", show_disabled = true, run = "mom:pyrokinesis.pyrokin_cauterize_left_leg" },
                { id = "5", label = "Right Leg",  description = "Cauterize wounds on the right leg.", hotkey = "5", show_disabled = true, run = "mom:pyrokinesis.pyrokin_cauterize_right_leg" },
                { id = "6", label = "Torso",      description = "Cauterize wounds on the torso.",     hotkey = "6", show_disabled = true, run = "mom:pyrokinesis.pyrokin_cauterize_body" },
                { id = "7", label = "Nevermind.", description = "Do nothing for now.",                hotkey = "7", show_disabled = true, run = "mom:pyrokinesis.no_effect" },
            },
        }, p)
        return true
    end,
})

hooks.define({
    id = "mom:pyrokinesis.spell_pyrokin_banish_heat.can",
    kind = "query",
    params = {},
    run = function(_) return true end,
})

hooks.define({
    id = "mom:pyrokinesis.spell_pyrokin_banish_heat",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        helpers.cast_spell(actor, "pyrokin_banish_thermogenesis", false, nil)
        helpers.msg("The heated air you have been maintaining returns to normal.", "neutral", actor)
        return true
    end,
})

local HEAT_TIERS = {
    {
        hook = "mom:pyrokinesis.spell_pyrokin_summon_heat_1",
        spell = "pyrokin_summon_thermogenesis_1",
        msg = "The air nearby grows slightly warmer.",
        drain_spell = "psionic_drained_difficulty_two",
    },
    {
        hook = "mom:pyrokinesis.spell_pyrokin_summon_heat_2",
        spell = "pyrokin_summon_thermogenesis_2",
        msg = "Warm air swirls from the spot.",
        drain_spell = "psionic_drained_difficulty_four",
    },
    {
        hook = "mom:pyrokinesis.spell_pyrokin_summon_heat_3",
        spell = "pyrokin_summon_thermogenesis_3",
        msg = "Hot air swirls from the spot.",
        drain_spell = "psionic_drained_difficulty_six",
    },
    {
        hook = "mom:pyrokinesis.spell_pyrokin_summon_heat_4",
        spell = "pyrokin_summon_thermogenesis_4",
        msg = "The air grows as hot as a summer day.",
        drain_spell = "psionic_drained_difficulty_eight",
    },
}

for i = 1, #HEAT_TIERS do
    local ht = HEAT_TIERS[i]
    hooks.define({
        id = ht.hook .. ".can",
        kind = "query",
        params = {},
        run = function(_) return true end,
    })

    hooks.define({
        id = ht.hook,
        kind = "action",
        params = { actor = "creature?" },
        run = function(p)
            local actor = helpers.resolve_actor(p)
            helpers.cast_spell(actor, ht.spell, false, {
                targeted = true,
                message = helpers.expand_text(ht.msg, actor),
            })
            helpers.cast_spell(actor, ht.drain_spell, false, { hit_self = true })
            return true
        end,
    })
end

hooks.define({
    id = "mom:pyrokinesis.spell_pyrokin_thermogenesis_selector",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        menus.choose(actor, {
            title = "Select an option",
            allow_cancel = false,
            choices = {
                { id = "1", label = "Minor thermogenesis",           description = "Raise the temperature a few degrees.",                      hotkey = "1", show_disabled = true, run = "mom:pyrokinesis.spell_pyrokin_summon_heat_1" },
                { id = "2", label = "Lesser thermogenesis",          description = "Raise the temperature from a summer night to a summer day.", hotkey = "2", show_disabled = true, run = "mom:pyrokinesis.spell_pyrokin_summon_heat_2" },
                { id = "3", label = "Greater thermogenesis",         description = "Raise the temperature from winter to early fall.",           hotkey = "3", show_disabled = true, run = "mom:pyrokinesis.spell_pyrokin_summon_heat_3" },
                { id = "4", label = "Major thermogenesis",           description = "Raise the temperature from winter to summer.",               hotkey = "4", show_disabled = true, run = "mom:pyrokinesis.spell_pyrokin_summon_heat_4" },
                { id = "5", label = "Banish all thermogenesis nodes", description = "Stop all current thermogenesis.",                           hotkey = "5", show_disabled = true, run = "mom:pyrokinesis.spell_pyrokin_banish_heat" },
                { id = "6", label = "Nevermind",                     description = "Do nothing for now.",                                        hotkey = "6", show_disabled = true, run = "mom:pyrokinesis.no_effect" },
            },
        }, p)
        return true
    end,
})

hooks.define({
    id = "mom:pyrokinesis.pyrokin_intensify_flames",
    kind = "action",
    params = { actor = "creature?", pos = "tripoint?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local target_pos = p and p.pos or nil
        if helpers.is_avatar(actor) then
            local range = math.max(1, math.min(60, math.floor(helpers.spell_level(actor, "pyrokinetic_intensify_flames") + 4)))
            local picked = services.targeting.choose_visible_map_square(services.translate("Choose target."), range)
            if not picked then
                return false
            end
            target_pos = picked
        end
        if target_pos and helpers.pos_in_field(target_pos, "fd_fire") then
            helpers.add_field_area(target_pos, "fd_fire", { radius = 0, intensity = 1 })
        end
        helpers.cast_spell(actor, "pyrokinetic_intensify_flames_target_creature", false, target_pos and { target = target_pos } or nil)
        return true
    end,
})

hooks.define({
    id = "mom:pyrokinesis.pyro_matrix_boost",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if (helpers.has_trait(actor, "PYROKINETIC") or helpers.has_trait(actor, "PSYCHIC_KNACK"))
           and helpers.wielded_has_flag(actor, "MATRIX_CRYSTAL_PYROKINESIS") then
            helpers.set_spell_adj(actor, "caster_level", "PYROKINETIC", "", "", 6, "=")
            helpers.set_spell_adj(actor, "caster_level", "", "pyrokinetic_flash_knack", "", 6, "=")
            helpers.set_spell_adj(actor, "caster_level", "", "pyrokinetic_intensify_flames_knack", "", 6, "=")
            helpers.set_spell_adj(actor, "caster_level", "", "pyrokinetic_eruption_knack", "", 6, "=")
            helpers.set_spell_adj(actor, "caster_level", "", "pyrokinetic_call_flames_knack", "", 6, "=")
            helpers.set_spell_adj(actor, "caster_level", "", "pyrokinetic_cloak_knack", "", 6, "=")
            helpers.set_spell_adj(actor, "caster_level", "", "pyrokinetic_flamethrower_knack", "", 6, "=")
            helpers.set_spell_adj(actor, "caster_level", "", "pyrokinetic_aura_knack", "", 6, "=")
            helpers.set_spell_adj(actor, "caster_level", "", "pyrokinetic_blast_knack", "", 6, "=")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:pyrokinesis.nether_effect_check_pyrokinetic_fever",
    kind = "action",
    params = { actor = "creature?", school = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        return psionics.run_drain_consequence(
            actor,
            p,
            (p and p.school) == "PYROKINETIC" and helpers.vitamin(actor, "vitamin_psionic_drain") >= 75,
            function(drain, diff)
                return helpers.clamp((drain - 120) * 1.5, 0, 105) + helpers.clamp((drain - 180) * 3, 0, 375) + psionics.nether_attune_difficulty_scaler(diff) + 25
            end,
            function(drain)
                helpers.msg("You feel feverish and weak.", "bad", actor)
                helpers.add_effect(actor, "effect_nether_attunement_pyrokinetic_fever", 600 * helpers.rand_float(drain / 2, drain * 2))
            end,
            true
        )
    end,
})

hooks.define({
    id = "mom:pyrokinesis.nether_effect_check_pyrokinetic_fog",
    kind = "action",
    params = { actor = "creature?", school = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        return psionics.run_drain_consequence(
            actor,
            p,
            (p and p.school) == "PYROKINETIC" and helpers.vitamin(actor, "vitamin_psionic_drain") >= 85,
            function(drain, diff)
                return helpers.clamp(drain - 120, 0, 70) + helpers.clamp((drain - 190) * 2.5, 0, 375) + psionics.nether_attune_difficulty_scaler(diff) + 10
            end,
            function(drain)
                helpers.msg("Your skin feels a cycle of hot and cold flashes as the temperature drops and humidity rises.", "bad", actor)
                helpers.add_effect(actor, "effect_nether_attunement_pyrokinetic_fog", 240 * helpers.rand_float(drain / 2, drain * 2))
            end,
            true
        )
    end,
})

hooks.define({
    id = "mom:pyrokinesis.powers_in_nether_check_pyrokinesis_2",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return psionics.check_nether_matrix_crystal(helpers.resolve_actor(p), "MATRIX_CRYSTAL_PYROKINESIS")
    end,
})

hooks.define({
    id = "mom:pyrokinesis.powers_in_nether_check_pyrokinesis",
    kind = "action",
    params = { actor = "creature?", school = "string?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_trait(actor, "PYROKINETIC")
           and (p and p.school) == "PYROKINETIC"
           and (hooks.query("mom:nether_attunement.near_nether_related_location", { actor = actor })
                or hooks.query("mom:nether_attunement.you_are_in_nether_location", { actor = actor })) then
            hooks.call("mom:pyrokinesis.powers_in_nether_check_pyrokinesis_2", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:pyrokinesis.psionics_pyrokinetic_channeling_failure",
    kind = "action",
    params = { actor = "creature?", school = "string?", success = "bool?", difficulty = "number?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local drain = helpers.vitamin(actor, "vitamin_psionic_drain")
        local diff = (p and p.difficulty) or 0
        if helpers.has_trait(actor, "PYROKINETIC")
           and (p and p.school) == "PYROKINETIC"
           and ((drain >= 200 and not helpers.has_proficiency(actor, "prof_contemplation_pyrokinesis"))
                or (p and p.success == false)
                or hooks.query("mom:nether_attunement.caught_in_nether_weather", {}))
           and helpers.prob((10 * math.max(1, ((diff - 1) - (helpers.skill_level(actor, "metaphysics") / 2)) * 15)) + drain, 1000) then
            helpers.msg("Your powers rage out of control!", "bad", actor)
            hooks.call("mom:psionic_maintenance.end_psi_powers", { actor = actor })
            helpers.add_effect(actor, "psionic_overload", (30 * (1 + (drain / 2))) * helpers.rand_float(1, diff))
            helpers.add_effect(actor, "effect_pyrokin_overload", (5 * (1 + (drain / 2))) * helpers.rand_float(1, diff))
            return true
        end
        return false
    end,
})
