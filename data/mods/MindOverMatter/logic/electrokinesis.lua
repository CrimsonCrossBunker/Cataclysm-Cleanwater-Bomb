-- Electrokinesis psionic powers, maintained channels, hacking interface, battery charging, and Nether checks.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.helpers")
local psionics = require("logic.shared.psionics")
local services = ccb.services

local HACKING_ITEMS = {
    "electrokinetic_electrohack_1",
    "electrokinetic_electrohack_2",
    "electrokinetic_electrohack_3",
    "electrokinetic_electrohack_4",
    "electrokinetic_electrohack_5",
    "electrokinetic_electrohack_6",
    "electrokinetic_electrohack_7",
    "electrokinetic_electrohack_8",
    "electrokinetic_electrohack_9",
    "electrokinetic_electrohack_10",
    "electrokinetic_electrohack_11",
    "electrokinetic_electrohack_12",
}

local HACKING_TIERS = {
    [0] = "electrokinetic_electrohack_1",
    [4] = "electrokinetic_electrohack_2",
    [8] = "electrokinetic_electrohack_3",
    [12] = "electrokinetic_electrohack_4",
    [16] = "electrokinetic_electrohack_5",
    [20] = "electrokinetic_electrohack_6",
    [24] = "electrokinetic_electrohack_7",
    [28] = "electrokinetic_electrohack_8",
    [32] = "electrokinetic_electrohack_9",
    [36] = "electrokinetic_electrohack_10",
    [40] = "electrokinetic_electrohack_11",
    [44] = "electrokinetic_electrohack_12",
}

local STANDARD_CHANNELED = {
    {
        effect = "effect_electrokin_melee_attacks",
        spell = "electrokinetic_melee_attacks",
        difficulty = 3,
        low_mult = 55, low_base = 240, high_mult = 90, high_base = 600,
        drain_hook = "mom:electrokinesis.electrokin_melee_attacks_drain",
        remove_hook = "mom:electrokinesis.electrokin_remove_melee_attacks",
        init_hook = "mom:electrokinesis.electrokin_melee_attacks_initiate",
        start_msg = "Lightning crackles between your fingers!",
    },
    {
        effect = "effect_electrokin_reduce_pain",
        spell = "electrokinetic_reduce_pain",
        difficulty = 4,
        low_mult = 120, low_base = 600, high_mult = 280, high_base = 1500,
        drain_hook = "mom:electrokinesis.electrokin_reduce_pain_drain",
        remove_hook = "mom:electrokinesis.electrokin_remove_reduce_pain",
        init_hook = "mom:electrokinesis.electrokin_reduce_pain_initiate",
        start_msg = "The aches and pains of post-Cataclysmic life fade, just a little.",
    },
    {
        effect = "effect_electrokin_see_electricity",
        spell = "electrokinetic_see_electric",
        knack_spell = "electrokinetic_see_electric_knack",
        low_mult = 150, low_base = 900, high_mult = 300, high_base = 1800,
        drain_hook = "mom:electrokinesis.electrokin_see_electricity_drain",
        remove_hook = "mom:electrokinesis.electrokin_remove_see_electricity",
        init_hook = "mom:electrokinesis.electrokin_see_electricity_initiate",
        start_msg = "You open your senses to the flow of current.",
    },
    {
        effect = "effect_electrokinetic_speed_boost",
        spell = "electrokinetic_speed_boost",
        difficulty = 6,
        low_mult = 18, low_base = 81, high_mult = 57, high_base = 286,
        drain_hook = "mom:electrokinesis.electrokin_speed_boost_drain",
        remove_hook = "mom:electrokinesis.electrokin_remove_speed_boost",
        init_hook = "mom:electrokinesis.electrokin_speed_boost_initiate",
        start_msg = "You enhance the functioning of your neurons.",
    },
    {
        effect = "effect_electrokin_zap_enemies",
        spell = "electrokinetic_zap_enemies",
        difficulty = 2,
        low_mult = 80, low_base = 300, high_mult = 225, high_base = 800,
        drain_hook = "mom:electrokinesis.electrokin_zap_enemies_drain",
        remove_hook = "mom:electrokinesis.electrokin_remove_zap_enemies",
        init_hook = "mom:electrokinesis.electrokin_zap_enemies_initiate",
        start_msg = "Your skin tingles.",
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
            return psionics.end_channeled_power(helpers.resolve_actor(p), { effect = spec.effect })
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
                    spell = spec.spell,
                    knack_spell = spec.knack_spell,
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

hooks.define({
    id = "mom:electrokinesis.electrokin_hacking_interface_drain",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return psionics.maintain_channeled_power(helpers.resolve_actor(p), {
            effect = "effect_electrokin_hacking_interface",
            spell = "electrokinetic_hacking_interface",
            knack_spell = "electrokinetic_hacking_interface_knack",
            low_mult = 45, low_base = 600, high_mult = 90, high_base = 1800,
            drain_hook = "mom:electrokinesis.electrokin_hacking_interface_drain",
        })
    end,
})

hooks.define({
    id = "mom:electrokinesis.electrokin_hacking_interface_switcher",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local val = (helpers.spell_level(actor, "electrokinetic_hacking_interface")
            + helpers.spell_level(actor, "electrokinetic_hacking_interface_knack"))
            * psionics.psionic_power_modifiers(actor)
        local item_id = HACKING_TIERS[val]
        if item_id then
            helpers.spawn_item(actor, item_id, 1, false, true)
        end
        return true
    end,
})

hooks.define({
    id = "mom:electrokinesis.electrokin_remove_hacking_interface_remove_item",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "effect_electrokin_hacking_interface") then
            for i = 1, #HACKING_ITEMS do
                helpers.remove_item(actor, HACKING_ITEMS[i])
            end
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:electrokinesis.electrokin_hacking_interface_updater",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "effect_electrokin_hacking_interface") then
            hooks.call("mom:electrokinesis.electrokin_remove_hacking_interface_remove_item", { actor = actor })
            hooks.call("mom:electrokinesis.electrokin_hacking_interface_switcher", { actor = actor })
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:electrokinesis.electrokin_remove_hacking_interface.can",
    kind = "query",
    params = { actor = "creature?" },
    run = function(p)
        return helpers.has_effect(helpers.resolve_actor(p), "effect_electrokin_hacking_interface")
    end,
})

hooks.define({
    id = "mom:electrokinesis.electrokin_remove_hacking_interface",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "effect_electrokin_hacking_interface") then
            hooks.call("mom:psionic_maintenance.power_maintenance_minus_one", { actor = actor })
            hooks.call("mom:electrokinesis.electrokin_remove_hacking_interface_remove_item", { actor = actor })
            helpers.remove_effect(actor, "effect_electrokin_hacking_interface")
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:electrokinesis.electrokin_hacking_interface_initiate",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "effect_electrokin_hacking_interface") then
            return psionics.start_channeled_power(actor, {
                effect = "effect_electrokin_hacking_interface",
                message = "You now have the ability to hack into nearby electronics.",
                spell = "electrokinetic_hacking_interface",
                knack_spell = "electrokinetic_hacking_interface_knack",
                low_mult = 45, low_base = 600, high_mult = 90, high_base = 1800,
                drain_hook = "mom:electrokinesis.electrokin_hacking_interface_drain",
                on_start = function(a)
                    hooks.call("mom:electrokinesis.electrokin_hacking_interface_switcher", { actor = a })
                end,
            })
        end
        hooks.call("mom:electrokinesis.electrokin_remove_hacking_interface", { actor = actor })
        return false
    end,
})

hooks.define({
    id = "mom:electrokinesis.electrokin_lightning_aura_drain",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        return psionics.maintain_channeled_power(helpers.resolve_actor(p), {
            effect = "effect_electrokinetic_lightning_aura",
            spell = "electrokinetic_lightning_aura",
            difficulty = 8,
            low_mult = 15, low_base = 60, high_mult = 25, high_base = 250,
            drain_hook = "mom:electrokinesis.electrokin_lightning_aura_drain",
        })
    end,
})

hooks.define({
    id = "mom:electrokinesis.electrokin_lightning_aura_effects",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "effect_electrokinetic_lightning_aura") then
            local max_r = math.floor(math.min(((helpers.spell_level(actor, "electrokinetic_lightning_aura") * 0.33) + 2) * psionics.psionic_power_modifiers(actor), 10))
            local pos = helpers.find_location(actor, {
                wsel = { kind = "monster", id = helpers.safe_id("monster", "") },
                wopts = { target_min_radius = 0, target_max_radius = max_r },
            })
            if pos then
                helpers.set_global("lightning_aura_nearby_target", pos)
                helpers.cast_spell(actor, "electrokinetic_lightning_aura_attack_placeholder", false, { target = pos })
            end
            helpers.cast_spell(actor, "electrokinetic_lightning_aura_spark", false, nil)
            hooks.schedule(5, "mom:electrokinesis.electrokin_lightning_aura_effects", { actor = actor }, actor and { scope = "character", actor = actor } or nil)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:electrokinesis.electrokin_remove_lightning_aura.can",
    kind = "query",
    params = { actor = "creature?" },
    run = function(p)
        return helpers.has_effect(helpers.resolve_actor(p), "effect_electrokinetic_lightning_aura")
    end,
})

hooks.define({
    id = "mom:electrokinesis.electrokin_remove_lightning_aura",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "effect_electrokinetic_lightning_aura") then
            hooks.call("mom:psionic_maintenance.power_maintenance_minus_one", { actor = actor })
            helpers.remove_effect(actor, "effect_electrokinetic_lightning_aura")
            helpers.add_effect(actor, "effect_electrokinetic_lightning_aura_aftershock", 5)
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:electrokinesis.electrokin_lightning_aura_initiate",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "effect_electrokinetic_lightning_aura") then
            return psionics.start_channeled_power(actor, {
                effect = "effect_electrokinetic_lightning_aura",
                message = "The air around you begins crackling with electricity!",
                add_before_maintenance = true,
                spell = "electrokinetic_lightning_aura",
                low_mult = 15, low_base = 60, high_mult = 25, high_base = 250,
                drain_hook = "mom:electrokinesis.electrokin_lightning_aura_drain",
                on_start = function(a)
                    hooks.call("mom:electrokinesis.electrokin_lightning_aura_effects", { actor = a })
                end,
            })
        end
        hooks.call("mom:electrokinesis.electrokin_remove_lightning_aura", { actor = actor })
        return false
    end,
})

hooks.define({
    id = "mom:electrokinesis.electrokin_monster_paralysis",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        local dur = helpers.rand_float(1.5, 4)
        if not (helpers.has_effect(actor, "effect_electrokinetic_speed_boost")
                or helpers.has_effect(actor, "effect_monster_neuro_acceleration")) then
            helpers.add_effect(actor, "downed", dur)
            helpers.add_effect(actor, "psi_dazed", dur)
            helpers.add_effect(actor, "effect_electrokin_paralysis", dur)
        else
            helpers.msg("Your control over your own nerve impulses prevent the attack from taking hold.", "good", actor)
        end
        return true
    end,
})

hooks.define({
    id = "mom:electrokinesis.electrokin_pain_immune_off",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.has_effect(actor, "effect_electrokinetic_pain_immune") then
            if actor then
                local stored = helpers.var_num(actor, "electrokin_pain_value")
                local rebound = helpers.var_num(actor, "electrokin_pain_rebound_bonus")
                local pain_delta = math.floor(stored + math.max(rebound, math.floor(stored / 10)))
                local eff_gid = helpers.safe_id("effect", "effect_electrokinetic_pain_immune")
                if eff_gid then
                    services.effects.remove_with_pain_delta(actor, eff_gid, pain_delta, { exact_base = false })
                end
                helpers.set_var(actor, "electrokin_pain_value", 0)
                helpers.set_var(actor, "electrokin_pain_rebound_bonus", 0)
            end
            return true
        end
        return false
    end,
})

hooks.define({
    id = "mom:electrokinesis.electrokin_pain_immune_on",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if not helpers.has_effect(actor, "effect_electrokinetic_pain_immune") then
            local raw_pain_before_block = helpers.char_pain(actor)
            helpers.add_effect(actor, "effect_electrokinetic_pain_immune", 3600)
            if actor and helpers.has_effect(actor, "effect_electrokinetic_pain_immune") then
                local br = services.needs.get_base_pain(actor)
                local base_pain = (br.ok and br.value) or 0
                helpers.set_var(actor, "electrokin_pain_value", base_pain)
                services.needs.set_base_pain(actor, 0)
                helpers.set_var(actor, "electrokin_pain_rebound_bonus", math.floor((raw_pain_before_block - helpers.char_pain(actor)) / 10))
                local lvl = helpers.spell_level(actor, "electrokinetic_pain_immune") + helpers.spell_level(actor, "electrokinetic_pain_immune_knack")
                local mod = psionics.psionic_power_modifiers(actor)
                hooks.schedule(
                    helpers.rand_int(((lvl * 8) + 60) * mod, ((lvl * 13) + 150) * mod),
                    "mom:electrokinesis.electrokin_pain_immune_off",
                    { actor = actor },
                    { scope = "character", actor = actor }
                )
            end
            return true
        end
        helpers.msg("You are already under the effects of Analgesic Block!", "mixed", actor)
        return false
    end,
})

hooks.define({
    id = "mom:electrokinesis.electrokin_paralysis",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p, false)
        if actor == nil then
            return false
        end
        local caster = helpers.resolve_target(p)
        if not (helpers.has_effect(actor, "effect_electrokinetic_speed_boost")
                or helpers.has_effect(actor, "effect_monster_neuro_acceleration")) then
            local cs = helpers.char_snap(caster)
            local intel = (((cs and cs.stats and cs.stats.intelligence) or 0) + 10) / 20
            local lvl = helpers.spell_level(caster, "electrokinetic_paralysis")
            local scale = helpers.var_num(caster, "nether_attunement_power_scaling")
            helpers.set_var(actor, "paralysis_electrokin_intelligence", intel)
            helpers.set_var(actor, "paralysis_electrokin_power_level", lvl)
            helpers.set_var(actor, "nether_attunement_paralysis_scaling", scale)
            local min_d = math.min((((lvl * 0.2) + 1) * intel) * scale, 5)
            local max_d = math.min((((lvl * 0.35) + 3) * intel) * scale, 5)
            local dur = helpers.rand_float(min_d, max_d)
            helpers.add_effect(actor, "downed", dur)
            helpers.add_effect(actor, "psi_dazed", dur)
            helpers.add_effect(actor, "effect_electrokin_paralysis", dur)
            helpers.msg("You overload the target's neurons!", "good", caster or actor)
        else
            helpers.msg("You attempt to overload the target's neurons but nothing happens!", "bad", caster or actor)
        end
        return true
    end,
})

hooks.define({
    id = "mom:electrokinesis.electrokin_speed_boost_target_checker",
    kind = "action",
    params = { actor = "creature?", target = "creature?" },
    run = function(p)
        local actor = helpers.resolve_actor(p)
        if helpers.is_avatar(actor) then
            hooks.call("mom:electrokinesis.electrokin_speed_boost_initiate", { actor = actor })
            return true
        end
        local caster = helpers.resolve_target(p) or actor
        local cs = helpers.char_snap(caster)
        local intel = (((cs and cs.stats and cs.stats.intelligence) or 0) + 10) / 20
        local lvl = helpers.spell_level(caster, "electrokinetic_speed_boost")
        local scale = helpers.var_num(caster, "nether_attunement_power_scaling")
        helpers.set_var(actor, "speed_boost_electrokin_intelligence", intel)
        helpers.set_var(actor, "speed_boost_electrokin_power_level", lvl)
        helpers.set_var(actor, "nether_attunement_speed_boost_scaling", scale)
        local dur = helpers.rand_float(((lvl * 9) + 40) * intel * scale, ((lvl * 28) + 143) * intel * scale)
        helpers.add_effect(actor, "effect_electrokinetic_speed_boost_npc", dur)
        return false
    end,
})
